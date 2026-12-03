// Copyright (C) 2007-2026  CEA, EDF, OPEN CASCADE
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307 USA
//
// See http://www.salome-platform.org/ or email : webmaster.salome@opencascade.com
//
// File      : SMESH_AppleUtils.hxx
// Purpose   : macOS-only helpers (header only). The whole content is compiled
//             on macOS only: this file is empty on the other platforms.
//
#ifndef __SMESH_AppleUtils_HXX__
#define __SMESH_AppleUtils_HXX__

#if defined(__APPLE__)

#include <pthread.h>

#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>

// declared here to avoid including <sys/sysctl.h> (it pulls Mach headers)
extern "C" int sysctlbyname( const char*, void*, size_t*, void*, size_t );

namespace SMESHUtils
{
  //================================================================================
  /*!
   * \brief Stack size of the secondary threads created by SMESH on macOS.
   *
   * The default stack of a secondary thread is 512 KB on macOS, against 8 MB
   * (ulimit -s) on Linux. Meshing algorithms (recursive OCCT and mesher code)
   * run in such threads and overflow it (EXC_BAD_ACCESS).
   * Can be changed with SMESH_THREAD_STACK_SIZE_MB (>= 1).
   */
  //================================================================================

  inline size_t AppleThreadStackSize()
  {
    size_t sizeMB = 8;
    if ( const char* env = std::getenv( "SMESH_THREAD_STACK_SIZE_MB" ))
    {
      long v = std::strtol( env, nullptr, 10 );
      if ( v >= 1 )
        sizeMB = size_t( v );
    }
    return sizeMB * 1024 * 1024; // a multiple of the page size (16 KB on arm64)
  }

  //================================================================================
  /*!
   * \brief Minimal std::thread replacement whose stack size can be set
   *        (std::thread uses the 512 KB default stack of macOS).
   */
  //================================================================================

  class AppleThread
  {
  public:
    explicit AppleThread( std::function< void() > func,
                          size_t                  stackSize = AppleThreadStackSize() )
    {
      pthread_attr_t attr;
      pthread_attr_init( &attr );
      pthread_attr_setstacksize( &attr, stackSize );
      std::function< void() >* f = new std::function< void() >( std::move( func ));
      int err = pthread_create( &_thread, &attr, &AppleThread::run, f );
      pthread_attr_destroy( &attr );
      if ( err != 0 )
      {
        delete f;
        throw std::runtime_error( "SMESHUtils::AppleThread: pthread_create() failed" );
      }
      _joinable = true;
    }
    AppleThread( AppleThread&& other ) noexcept
      : _thread( other._thread ), _joinable( other._joinable )
    {
      other._joinable = false;
    }
    AppleThread( const AppleThread& )            = delete;
    AppleThread& operator=( const AppleThread& ) = delete;
    AppleThread& operator=( AppleThread&& )      = delete;

    ~AppleThread()
    {
      if ( _joinable ) // same contract as std::thread
        std::terminate();
    }
    bool joinable() const { return _joinable; }
    void join()
    {
      if ( _joinable )
      {
        pthread_join( _thread, nullptr );
        _joinable = false;
      }
    }
    void detach()
    {
      if ( _joinable )
      {
        pthread_detach( _thread );
        _joinable = false;
      }
    }

  private:
    static void* run( void* arg )
    {
      std::unique_ptr< std::function< void() > > f( static_cast< std::function< void() >* >( arg ));
      try {
        (*f)();
      }
      catch (...) {
        std::terminate(); // same as an exception escaping a std::thread
      }
      return nullptr;
    }

    pthread_t _thread;
    bool      _joinable = false;
  };

  //================================================================================
  /*!
   * \brief Return "DYLD_LIBRARY_PATH='<current value>' " to put in front of a
   *        command run through /bin/sh (system(), popen()).
   *
   * /bin/sh is protected by SIP: dyld removes all DYLD_* variables when it is
   * started, so the program run by the shell does not get them. A variable
   * assignment written in the command line is set again by the shell for
   * that program. Empty string if DYLD_LIBRARY_PATH is not set.
   */
  //================================================================================

  inline std::string DyldEnvPrefix()
  {
    const char* value = std::getenv( "DYLD_LIBRARY_PATH" );
    if ( !value || !value[0] )
      return std::string();
    std::string quoted = "'";
    for ( const char* c = value; *c; ++c )
      if ( *c == '\'' )
        quoted += "'\\''";
      else
        quoted += *c;
    quoted += "'";
    return "DYLD_LIBRARY_PATH=" + quoted + " ";
  }

  //================================================================================
  /*!
   * \brief Total and free physical memory in bytes (sysinfo() does not exist
   *        on macOS). Return a negative value in failure case.
   */
  //================================================================================

  inline int64_t AppleTotalRAM()
  {
    uint64_t mem = 0;
    size_t   len = sizeof( mem );
    if ( sysctlbyname( "hw.memsize", &mem, &len, nullptr, 0 ) != 0 )
      return -1;
    return int64_t( mem );
  }

  inline int64_t AppleFreeRAM()
  {
    uint32_t nbFreePages = 0;
    size_t   len         = sizeof( nbFreePages );
    if ( sysctlbyname( "vm.page_free_count", &nbFreePages, &len, nullptr, 0 ) != 0 )
      return -1;
    int64_t pageSize = 0;
    len = sizeof( pageSize );
    if ( sysctlbyname( "hw.pagesize", &pageSize, &len, nullptr, 0 ) != 0 )
      return -1;
    return int64_t( nbFreePages ) * pageSize;
  }
}

#endif // __APPLE__

#endif // __SMESH_AppleUtils_HXX__
