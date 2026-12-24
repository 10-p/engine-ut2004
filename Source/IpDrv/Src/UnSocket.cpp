/*============================================================================
	UnSocket.cpp: Common interface for WinSock and BSD sockets.

	Revision history:
		* Created by Mike Danylchuk
============================================================================*/

#include "UnIpDrv.h"

/*----------------------------------------------------------------------------
	Resolve.
----------------------------------------------------------------------------*/

TCHAR* SocketHostError( INT Code )
{
#if __WINSOCK__
	return(SocketError(Code));
#elif __BSD_SOCKETS__
	// True BSD systems (like OS X) use "h_errno" instead of
	//  "errno" for gethostbyname() failures, so we need to
	//  catch this here.  --ryan.
#if __BSD_SOCKETS_TRUE_BSD__
	if (Code == -1)
		Code = h_errno;  // This is "errno" on Linux.
#endif

	return(SocketError(Code));
#endif
}

// Resolution thread entrypoint.
#if __UNIX__
void* ResolveThreadEntry( void* Arg )
#else
DWORD STDCALL ResolveThreadEntry( void* Arg )
#endif
{
#ifndef _XBOX
	FResolveInfo* Info = (FResolveInfo*)Arg;
	check(gethostbyname_mutex != NULL);
	IpSetInt( Info->Addr, 0 );
	HOSTENT* HostEnt = NULL;
	INT e = 0;
	bool locked = false;
	for( INT i=0; i<3; i++)
	{
		locked = true;
		gethostbyname_mutex->Lock();
		HostEnt = gethostbyname( Info->HostName );
		if( HostEnt )
			break;
#if __WINSOCK__
		e = WSAGetLastError();
#else
		e = WSAGetLastHostError();
#endif
		if( e == WSAHOST_NOT_FOUND || e == WSANO_DATA)
			break;
		locked = false;
		gethostbyname_mutex->Unlock();  // Let someone else try while we sleep.
		appSleep(1);
	}

	if( HostEnt==NULL || HostEnt->h_addrtype!=PF_INET )
		appStrncpy( Info->Error, *FString::Printf( TEXT("Can't find host %s (%s)"), appFromAnsi(Info->HostName), SocketHostError(e) ), ARRAY_COUNT(Info->Error) );
	else
		Info->Addr = *(in_addr*)( *HostEnt->h_addr_list );
	Info->ThreadId = 0;

	if (locked)
		gethostbyname_mutex->Unlock();

#if __UNIX__
	pthread_exit( NULL );
#endif
#endif
	return 0;
}

/*----------------------------------------------------------------------------
	Initialization.
----------------------------------------------------------------------------*/

UBOOL InitSockets( FString& Error )
{
	guard(InitSockets);

	// Init names.
	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name) extern IPDRV_API FName IPDRV_##name; IPDRV_##name=FName(TEXT(#name),FNAME_Intrinsic);
	#define AUTOGENERATE_FUNCTION(cls,idx,name)
	#include "IpDrvClasses.h"
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef DECLARE_NAME
	#undef NAMES_ONLY

	UBOOL Mismatch = false;
	#define VERIFY_CLASS_SIZES
	#define NAMES_ONLY
	#define AUTOGENERATE_NAME(name)
	#define AUTOGENERATE_FUNCTION(cls,idx,name)
	#include "IpDrvClasses.h"
	#undef AUTOGENERATE_FUNCTION
	#undef AUTOGENERATE_NAME
	#undef NAMES_ONLY
	#undef VERIFY_CLASS_SIZES
	if( Mismatch )
		appErrorf(TEXT("IpDrv C++/UnrealScript class size mismatch"));

	check(gethostbyname_mutex != NULL);

#if __WINSOCK__
	// Init WSA.
	static UBOOL Tried = 0;
	if( !Tried )
	{
#ifdef _XBOX
		XNetStartupParams xnsp;
		memset( &xnsp, 0, sizeof( xnsp ) );
		xnsp.cfgSizeOfStruct = sizeof( XNetStartupParams );
		xnsp.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
		xnsp.cfgPrivatePoolSizeInPages		= 24; //12
		xnsp.cfgEnetReceiveQueueLength		= 8;
		xnsp.cfgIpFragMaxSimultaneous		= 4;
		xnsp.cfgSockMaxSockets				= 64;
		xnsp.cfgSockDefaultRecvBufsizeInK	= 255; //16
		xnsp.cfgSockDefaultSendBufsizeInK	= 255; //16
		xnsp.cfgKeyRegMax					= 4;
		xnsp.cfgSecRegMax					= 4;
		xnsp.cfgQosDataLimitDiv4			= 128;

		XNetStartup( &xnsp );
#endif
		Tried = 1;
		WSADATA WSAData;
		INT Code = WSAStartup( 0x0101, &WSAData );
		if( Code==0 )
		{
			GIpDrvInitialized = 1;
			debugf
			(
				NAME_Init,
				TEXT("WinSock: version %i.%i (%i.%i), MaxSocks=%i, MaxUdp=%i"),
				WSAData.wVersion>>8,WSAData.wVersion&255,
				WSAData.wHighVersion>>8,WSAData.wHighVersion&255,
				WSAData.iMaxSockets,WSAData.iMaxUdpDg
			);
			//debugf( NAME_Init, TEXT("WinSock: %s"), WSAData.szDescription );
		} else {
			TCHAR Error256[256];
			appSprintf( Error256, TEXT("WSAStartup failed (%s)"), SocketError(Code) );
			Error = FString::Printf( TEXT("%s"), Error256 );
		}
	}
#elif __BSD_SOCKETS__
	GIpDrvInitialized = 1;
#endif

	return GIpDrvInitialized;
	unguard;
}

/*----------------------------------------------------------------------------
	Errors.
----------------------------------------------------------------------------*/

//
// Convert error code to text.
//
TCHAR* SocketError( INT Code )
{
#if __WINSOCK__
	if( Code == -1 )
		Code = WSAGetLastError();
	switch( Code )
	{
		case WSAEINTR:				return TEXT("WSAEINTR");
		case WSAEBADF:				return TEXT("WSAEBADF");
		case WSAEACCES:				return TEXT("WSAEACCES");
		case WSAEFAULT:				return TEXT("WSAEFAULT");
		case WSAEINVAL:				return TEXT("WSAEINVAL");
		case WSAEMFILE:				return TEXT("WSAEMFILE");
		case WSAEWOULDBLOCK:		return TEXT("WSAEWOULDBLOCK");
		case WSAEINPROGRESS:		return TEXT("WSAEINPROGRESS");
		case WSAEALREADY:			return TEXT("WSAEALREADY");
		case WSAENOTSOCK:			return TEXT("WSAENOTSOCK");
		case WSAEDESTADDRREQ:		return TEXT("WSAEDESTADDRREQ");
		case WSAEMSGSIZE:			return TEXT("WSAEMSGSIZE");
		case WSAEPROTOTYPE:			return TEXT("WSAEPROTOTYPE");
		case WSAENOPROTOOPT:		return TEXT("WSAENOPROTOOPT");
		case WSAEPROTONOSUPPORT:	return TEXT("WSAEPROTONOSUPPORT");
		case WSAESOCKTNOSUPPORT:	return TEXT("WSAESOCKTNOSUPPORT");
		case WSAEOPNOTSUPP:			return TEXT("WSAEOPNOTSUPP");
		case WSAEPFNOSUPPORT:		return TEXT("WSAEPFNOSUPPORT");
		case WSAEAFNOSUPPORT:		return TEXT("WSAEAFNOSUPPORT");
		case WSAEADDRINUSE:			return TEXT("WSAEADDRINUSE");
		case WSAEADDRNOTAVAIL:		return TEXT("WSAEADDRNOTAVAIL");
		case WSAENETDOWN:			return TEXT("WSAENETDOWN");
		case WSAENETUNREACH:		return TEXT("WSAENETUNREACH");
		case WSAENETRESET:			return TEXT("WSAENETRESET");
		case WSAECONNABORTED:		return TEXT("WSAECONNABORTED");
		case WSAECONNRESET:			return TEXT("WSAECONNRESET");
		case WSAENOBUFS:			return TEXT("WSAENOBUFS");
		case WSAEISCONN:			return TEXT("WSAEISCONN");
		case WSAENOTCONN:			return TEXT("WSAENOTCONN");
		case WSAESHUTDOWN:			return TEXT("WSAESHUTDOWN");
		case WSAETOOMANYREFS:		return TEXT("WSAETOOMANYREFS");
		case WSAETIMEDOUT:			return TEXT("WSAETIMEDOUT");
		case WSAECONNREFUSED:		return TEXT("WSAECONNREFUSED");
		case WSAELOOP:				return TEXT("WSAELOOP");
		case WSAENAMETOOLONG:		return TEXT("WSAENAMETOOLONG");
		case WSAEHOSTDOWN:			return TEXT("WSAEHOSTDOWN");
		case WSAEHOSTUNREACH:		return TEXT("WSAEHOSTUNREACH");
		case WSAENOTEMPTY:			return TEXT("WSAENOTEMPTY");
		case WSAEPROCLIM:			return TEXT("WSAEPROCLIM");
		case WSAEUSERS:				return TEXT("WSAEUSERS");
		case WSAEDQUOT:				return TEXT("WSAEDQUOT");
		case WSAESTALE:				return TEXT("WSAESTALE");
		case WSAEREMOTE:			return TEXT("WSAEREMOTE");
		case WSAEDISCON:			return TEXT("WSAEDISCON");
		case WSASYSNOTREADY:		return TEXT("WSASYSNOTREADY");
		case WSAVERNOTSUPPORTED:	return TEXT("WSAVERNOTSUPPORTED");
		case WSANOTINITIALISED:		return TEXT("WSANOTINITIALISED");
		case WSAHOST_NOT_FOUND:		return TEXT("WSAHOST_NOT_FOUND");
		case WSATRY_AGAIN:			return TEXT("WSATRY_AGAIN");
		case WSANO_RECOVERY:		return TEXT("WSANO_RECOVERY");
		case WSANO_DATA:			return TEXT("WSANO_DATA");
		case 0:						return TEXT("WSANO_ERROR");
		default:					return TEXT("WSA_Unknown");
	}
#elif __BSD_SOCKETS__
	if( Code == -1 )
		Code = errno;
	switch( Code )
	{
		case EINTR:					return TEXT("EINTR");
		case EBADF:					return TEXT("EBADF");
		case EACCES:				return TEXT("EACCES");
		case EFAULT:				return TEXT("EFAULT");
		case EINVAL:				return TEXT("EINVAL");
		case EMFILE:				return TEXT("EMFILE");
		case EWOULDBLOCK:			return TEXT("EWOULDBLOCK");
		case EINPROGRESS:			return TEXT("EINPROGRESS");
		case EALREADY:				return TEXT("EALREADY");
		case ENOTSOCK:				return TEXT("ENOTSOCK");
		case EDESTADDRREQ:			return TEXT("EDESTADDRREQ");
		case EMSGSIZE:				return TEXT("EMSGSIZE");
		case EPROTOTYPE:			return TEXT("EPROTOTYPE");
		case ENOPROTOOPT:			return TEXT("ENOPROTOOPT");
		case EPROTONOSUPPORT:		return TEXT("EPROTONOSUPPORT");
		case ESOCKTNOSUPPORT:		return TEXT("ESOCKTNOSUPPORT");
		case EOPNOTSUPP:			return TEXT("EOPNOTSUPP");
		case EPFNOSUPPORT:			return TEXT("EPFNOSUPPORT");
		case EAFNOSUPPORT:			return TEXT("EAFNOSUPPORT");
		case EADDRINUSE:			return TEXT("EADDRINUSE");
		case EADDRNOTAVAIL:			return TEXT("EADDRNOTAVAIL");
		case ENETDOWN:				return TEXT("ENETDOWN");
		case ENETUNREACH:			return TEXT("ENETUNREACH");
		case ENETRESET:				return TEXT("ENETRESET");
		case ECONNABORTED:			return TEXT("ECONNABORTED");
		case ECONNRESET:			return TEXT("ECONNRESET");
		case ENOBUFS:				return TEXT("ENOBUFS");
		case EISCONN:				return TEXT("EISCONN");
		case ENOTCONN:				return TEXT("ENOTCONN");
		case ESHUTDOWN:				return TEXT("ESHUTDOWN");
		case ETOOMANYREFS:			return TEXT("ETOOMANYREFS");
		case ETIMEDOUT:				return TEXT("ETIMEDOUT");
		case ECONNREFUSED:			return TEXT("ECONNREFUSED");
		case ELOOP:					return TEXT("ELOOP");
		case ENAMETOOLONG:			return TEXT("ENAMETOOLONG");
		case EHOSTDOWN:				return TEXT("EHOSTDOWN");
		case EHOSTUNREACH:			return TEXT("EHOSTUNREACH");
		case ENOTEMPTY:				return TEXT("ENOTEMPTY");
		case EUSERS:				return TEXT("EUSERS");
		case EDQUOT:				return TEXT("EDQUOT");
		case ESTALE:				return TEXT("ESTALE");
		case EREMOTE:				return TEXT("EREMOTE");
		case HOST_NOT_FOUND:		return TEXT("HOST_NOT_FOUND");
#if !defined(__EMSCRIPTEN__)
		// On Emscripten, TRY_AGAIN and NO_RECOVERY may alias other errno values
		case TRY_AGAIN:				return TEXT("TRY_AGAIN");
		case NO_RECOVERY:			return TEXT("NO_RECOVERY");
#endif
		case 0:						return TEXT("NO_ERROR");
		default:					return TEXT("Unknown");
	}
#endif
}

/*----------------------------------------------------------------------------
	Helper functions.
----------------------------------------------------------------------------*/

UBOOL IpMatches( sockaddr_in& A, sockaddr_in& B )
{
#if __WINSOCK__
	return	A.sin_addr.S_un.S_addr == B.sin_addr.S_un.S_addr
	&&		A.sin_port             == B.sin_port
	&&		A.sin_family           == B.sin_family;
#elif __BSD_SOCKETS__
	return	A.sin_addr.s_addr      == B.sin_addr.s_addr
	&&		A.sin_port             == B.sin_port
	&&		A.sin_family           == B.sin_family;
#endif
}

UBOOL IpAddressMatches( sockaddr_in& A, sockaddr_in& B )
{
#if __WINSOCK__
	return	A.sin_addr.S_un.S_addr	== B.sin_addr.S_un.S_addr
		&&	A.sin_family			== B.sin_family;
#elif __BSD_SOCKETS__
	return	A.sin_addr.s_addr	== B.sin_addr.s_addr
		&&	A.sin_family		== B.sin_family;
#endif
}

// FIXME
UBOOL IpAddressRangeMatches( sockaddr_in& A, sockaddr_in& B )
{
#if __WINSOCK__
	return	(A.sin_addr.S_un.S_addr & 0xFFFF0000) == (B.sin_addr.S_un.S_addr & 0xFFFF0000)
		&&	A.sin_family			== B.sin_family;
#elif __BSD_SOCKETS__
	return	(A.sin_addr.s_addr & 0xFFFF0000) == (B.sin_addr.s_addr & 0xFFFF0000)
		&&	A.sin_family		== B.sin_family;
#endif
}

void IpGetBytes( in_addr Addr, BYTE& Ip1, BYTE& Ip2, BYTE& Ip3, BYTE& Ip4 )
{
	Ip1 = IP(Addr,1);
	Ip2 = IP(Addr,2);
	Ip3 = IP(Addr,3);
	Ip4 = IP(Addr,4);
}

void IpSetBytes( in_addr& Addr, BYTE Ip1, BYTE Ip2, BYTE Ip3, BYTE Ip4 )
{
	IP(Addr,1) = Ip1;
	IP(Addr,2) = Ip2;
	IP(Addr,3) = Ip3;
	IP(Addr,4) = Ip4;
}

void IpGetInt( in_addr Addr, DWORD& Ip )
{
#if __WINSOCK__
	Ip = Addr.S_un.S_addr;
#elif __BSD_SOCKETS__
	Ip = Addr.s_addr;
#endif
}

void IpSetInt( in_addr& Addr, DWORD Ip )
{
#if __WINSOCK__
	Addr.S_un.S_addr = Ip;
#elif __BSD_SOCKETS__
	Addr.s_addr = Ip;
#endif
}

FString IpString( in_addr Addr, INT Port )
{
	guard(IpString);
	FString Result = FString::Printf( TEXT("%i.%i.%i.%i"), IP(Addr,1), IP(Addr,2), IP(Addr,3), IP(Addr,4) );
	if( Port )
		Result += FString::Printf( TEXT(":%i"), Port );
	return Result;
	unguard;
}

UBOOL SetNonBlocking( INT Socket )
{
#if __UNIX__
	INT pd_flags;
	pd_flags = fcntl( Socket, F_GETFL, 0 );
	pd_flags |= O_NONBLOCK;
	return fcntl( Socket, F_SETFL, pd_flags ) == 0;
#else
	DWORD NoBlock = 1;
	return  ioctlsocket( Socket, FIONBIO, &NoBlock ) == 0;
#endif
}

UBOOL SetSocketReuseAddr( INT Socket, UBOOL ReUse )
{
	INT optval = ReUse?1:0;
	// WinSock types optval as `const char*` where POSIX has `const void*`; char* converts to void*
	// implicitly, so the cast satisfies both.
	return setsockopt( Socket, SOL_SOCKET, SO_REUSEADDR, (const char *)&optval, sizeof(INT) ) == 0;
}


UBOOL SetSocketLinger( INT Socket )
{
	LINGER ling;
	ling.l_onoff  = 1;	// linger on
	ling.l_linger = 0;	// timeout in seconds
	return ( setsockopt( Socket, SOL_SOCKET, SO_LINGER, (LPSTR)&ling, sizeof(ling) ) == 0 );
}


UBOOL SetSocketRecvErr( INT Socket )
{
#ifdef LINUX
	int on = 1;
	return setsockopt(Socket, SOL_IP, IP_RECVERR, &on, sizeof (on)) == 0;
#else
	return 1;
#endif
}


INT SocketReady( SOCKET Socket, INT Wanted, INT TimeoutMs )
{
	INT Ready = 0;
#if __WINSOCK__
	// A Winsock fd_set holds socket handles, whatever their value; select() ignores its first argument.
	fd_set ReadSet, WriteSet, ExceptSet;
	FD_ZERO( &ReadSet );
	FD_ZERO( &WriteSet );
	FD_ZERO( &ExceptSet );
	FD_SET( Socket, &ReadSet );
	FD_SET( Socket, &WriteSet );
	FD_SET( Socket, &ExceptSet );
	TIMEVAL Time = { TimeoutMs / 1000, (TimeoutMs % 1000) * 1000 };
	if( select( 0, (Wanted & SOCKET_Readable) ? &ReadSet : NULL, (Wanted & SOCKET_Writable) ? &WriteSet : NULL,
		(Wanted & SOCKET_Exception) ? &ExceptSet : NULL, &Time ) == SOCKET_ERROR )
		return SOCKET_ERROR;
	if( (Wanted & SOCKET_Readable) && FD_ISSET( Socket, &ReadSet ) )
		Ready |= SOCKET_Readable;
	if( (Wanted & SOCKET_Writable) && FD_ISSET( Socket, &WriteSet ) )
		Ready |= SOCKET_Writable;
	if( (Wanted & SOCKET_Exception) && FD_ISSET( Socket, &ExceptSet ) )
		Ready |= SOCKET_Exception;
#else
	// poll() takes any descriptor (an fd_set only those below FD_SETSIZE) and skips a negative one. Its events
	// fall into select()'s sets as Linux sorts them: hang-up and error are readable, error is writable.
	pollfd Fd;
	Fd.fd		= Socket;
	Fd.events	= ((Wanted & SOCKET_Readable) ? POLLIN : 0) | ((Wanted & SOCKET_Writable) ? POLLOUT : 0)
				| ((Wanted & SOCKET_Exception) ? POLLPRI : 0);
	Fd.revents	= 0;
	if( poll( &Fd, 1, TimeoutMs ) == SOCKET_ERROR )
		return SOCKET_ERROR;
	if( Fd.revents & POLLNVAL )
	{
		errno = EBADF;
		return SOCKET_ERROR;
	}
	if( (Wanted & SOCKET_Readable) && (Fd.revents & (POLLIN | POLLHUP | POLLERR)) )
		Ready |= SOCKET_Readable;
	if( (Wanted & SOCKET_Writable) && (Fd.revents & (POLLOUT | POLLERR)) )
		Ready |= SOCKET_Writable;
	if( (Wanted & SOCKET_Exception) && (Fd.revents & POLLPRI) )
		Ready |= SOCKET_Exception;
#endif
	return Ready;
}


//
// FSocketData functions
//

FString FSocketData::GetString( UBOOL ShowPort )
{
	return IpString(Addr.sin_addr, ShowPort ? ntohs(Addr.sin_port) : 0 );
}

//
// FIpAddr functions
//

FIpAddr::FIpAddr( SOCKADDR_IN SockAddr )
{
	DWORD NetAddr;
	IpGetInt( SockAddr.sin_addr, NetAddr );
    Addr = ntohl(NetAddr);
	Port = ntohs(SockAddr.sin_port);
}

FString FIpAddr::GetString( UBOOL ShowPort )
{
	in_addr a;
	IpSetInt( a, htonl(Addr) );
	return IpString( a, ShowPort ? Port : 0);
}

SOCKADDR_IN FIpAddr::GetSockAddr()
{
	SOCKADDR_IN Result;
	Result.sin_family = AF_INET;
	Result.sin_port = htons(Port);
	IpSetInt( Result.sin_addr, htonl(Addr) );
	return Result;
}

/*----------------------------------------------------------------------------
	The End.
----------------------------------------------------------------------------*/

