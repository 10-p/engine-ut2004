/*=============================================================================
	TcpNetDriver.cpp: Unreal TCP/IP driver.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Tim Sweeney.

Notes:
	* See \msdev\vc98\include\winsock.h and \msdev\vc98\include\winsock2.h 
	  for Winsock WSAE* errors returned by Windows Sockets.
=============================================================================*/

#include "UnIpDrv.h"
#include "UnTcpNetDriver.h"

/*-----------------------------------------------------------------------------
	Declarations.
-----------------------------------------------------------------------------*/

/* yucky legacy hack. --ryan. */
#ifdef __linux__
#  ifndef MSG_ERRQUEUE
#    define MSG_ERRQUEUE 0x2000
#  endif
#endif

// Size of a UDP header.
#define IP_HEADER_SIZE     (20)
#define UDP_HEADER_SIZE    (IP_HEADER_SIZE+8)
#define SLIP_HEADER_SIZE   (UDP_HEADER_SIZE+4)
#define WINSOCK_MAX_PACKET (512)
#define NETWORK_MAX_PACKET (576)

// Variables.
UBOOL GIpDrvInitialized;

/*-----------------------------------------------------------------------------
	UTcpipConnection.
-----------------------------------------------------------------------------*/

//
// Windows socket class.
//
// Constructors and destructors.
UTcpipConnection::UTcpipConnection( SOCKET InSocket, UNetDriver* InDriver, sockaddr_in InRemoteAddr, EConnectionState InState, UBOOL InOpenedLocally, const FURL& InURL )
:	UNetConnection	( InDriver, InURL )
,	Socket			( InSocket )
,	RemoteAddr		( InRemoteAddr )
,	OpenedLocally	( InOpenedLocally )
{
	guard(UTcpipConnection::UTcpipConnection);

	// Init the connection.
	State                 = InState;
	MaxPacket			  = WINSOCK_MAX_PACKET;
	PacketOverhead		  = SLIP_HEADER_SIZE;
	OpenedTime			  = GCurrentTime;
	InitOut();

	// In connecting, figure out IP address.
	if( InOpenedLocally )
	{
		const TCHAR* s = *InURL.Host;
		INT i;
		for( i=0; i<4 && s!=NULL && *s>='0' && *s<='9'; i++ )
		{
			s = appStrchr(s,'.');
			if( s )
				s++;
		}
		if( i==4 && !s )
		{
			// Get numerical address directly.
			IpSetInt(RemoteAddr.sin_addr, inet_addr( appToAnsi(*InURL.Host)));
		}
		else
		{
			// Create thread to resolve the address.
			ResolveInfo = new FResolveInfo( *InURL.Host );
		}
	}
	unguard;
}

void UTcpipConnection::LowLevelSend( void* Data, INT Count )
{
	guard(UTcpipConnection::LowLevelSend);
	if( ResolveInfo )
	{
		// If destination address isn't resolved yet, send nowhere.
		if( !ResolveInfo->Resolved() )
		{
			// Host name still resolving.
			return;
		}
		else if( ResolveInfo->GetError() )
		{
			// Host name resolution just now failed.
			debugf( NAME_Log, TEXT("%s"), ResolveInfo->GetError() );
			Driver->ServerConnection->State = USOCK_Closed;
			delete ResolveInfo;
			ResolveInfo = NULL;
			return;
		}
		else
		{
			// Host name resolution just now succeeded.
			RemoteAddr.sin_addr = ResolveInfo->GetAddr();
			debugf( TEXT("Resolved %s (%s)"), ResolveInfo->GetHostName(), *IpString(ResolveInfo->GetAddr()) );
			delete ResolveInfo;
			ResolveInfo = NULL;
		}
	}
		// Send to remote.
	clock(Driver->SendCycles);
	sendto( Socket, (char *)Data, Count, 0, (sockaddr*)&RemoteAddr, sizeof(RemoteAddr) );
	unclock(Driver->SendCycles);
	unguard;
}

FString UTcpipConnection::LowLevelGetRemoteAddress()
{
	guard(UTcpipConnection::LowLevelGetRemoteAddress);
	return IpString(RemoteAddr.sin_addr,ntohs(RemoteAddr.sin_port));
	unguard;
}

FString UTcpipConnection::LowLevelDescribe()
{
	guard(UTcpipConnection::LowLevelDescribe);
	return FString::Printf
	(
		TEXT("%s %s state: %s"),
		*URL.Host,
		*IpString(RemoteAddr.sin_addr,ntohs(RemoteAddr.sin_port)),
			State==USOCK_Pending	?	TEXT("Pending")
		:	State==USOCK_Open		?	TEXT("Open")
		:	State==USOCK_Closed		?	TEXT("Closed")
		:								TEXT("Invalid")
	);
	unguard;
}

IMPLEMENT_CLASS(UTcpipConnection);

/*-----------------------------------------------------------------------------
	UTcpNetDriver.
-----------------------------------------------------------------------------*/

//
// Windows sockets network driver.
//
UBOOL UTcpNetDriver::InitConnect( FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error )
{
	guard(UTcpNetDriver::InitConnect);
	if( !Super::InitConnect( InNotify, ConnectURL, Error ) )
		return 0;
	if( !InitBase( 1, InNotify, ConnectURL, Error ) )
		return 0;

	// Connect to remote.
	sockaddr_in TempAddr;
	TempAddr.sin_family           = AF_INET;
	TempAddr.sin_port             = htons(ConnectURL.Port);
	IpSetBytes(TempAddr.sin_addr, 0, 0, 0, 0);

	// Create new connection.
	ServerConnection = new UTcpipConnection( Socket, this, TempAddr, USOCK_Pending, 1, ConnectURL );
	debugf( NAME_DevNet, TEXT("Game client on port %i, rate %i"), ntohs(LocalAddr.sin_port), ServerConnection->CurrentNetSpeed );

	// Create channel zero.
	GetServerConnection()->CreateChannel( CHTYPE_Control, 1, 0 );

	return 1;
	unguard;
}

UBOOL UTcpNetDriver::InitListen( FNetworkNotify* InNotify, FURL& LocalURL, FString& Error )
{
	guard(UTcpNetDriver::InitListen);
	if( !Super::InitListen( InNotify, LocalURL, Error ) )
		return 0;
	if( !InitBase( 0, InNotify, LocalURL, Error ) )
		return 0;

	// Update result URL.
	LocalURL.Host = IpString(LocalAddr.sin_addr);
	LocalURL.Port = ntohs( LocalAddr.sin_port );
	debugf( NAME_DevNet, TEXT("TcpNetDriver on port %i"), LocalURL.Port );

	return 1;
	unguard;
}

void UTcpNetDriver::TickDispatch( FLOAT DeltaTime )
{
	guard(UTcpNetDriver::TickDispatch);
	Super::TickDispatch( DeltaTime );

	FLOAT TCPNetDriverTime = 0.f;
	clock(TCPNetDriverTime);
	// Process all incoming packets.
	BYTE Data[NETWORK_MAX_PACKET];
	sockaddr_in FromAddr;
	for( ; ; )
	{
		// Get data, if any.
		clock(RecvCycles);
		INT FromSize = sizeof(FromAddr);
		INT Size = recvfrom( Socket, (char*)Data, sizeof(Data), 0, (sockaddr*)&FromAddr, GCC_OPT_INT_CAST &FromSize );
		unclock(RecvCycles);
		// Handle result.
		if( Size==SOCKET_ERROR )
		{
			INT Error = WSAGetLastError();
			if( Error == WSAEWOULDBLOCK )
			{
				// No data
				break;
			}
			else
			{
                #ifdef __linux__
                    // determine IP address where problem originated. --ryan.
                    recvfrom(Socket, NULL, 0, MSG_ERRQUEUE, (sockaddr*)&FromAddr, GCC_OPT_INT_CAST &FromSize );
                #endif
                
				if( Error != UDP_ERR_PORT_UNREACH )
				{
					static UBOOL FirstError=1;
					if( FirstError )
						debugf( TEXT("UDP recvfrom error: %i from %s:%d"), WSAGetLastError(), *IpString(FromAddr.sin_addr), ntohs(FromAddr.sin_port) );
					FirstError = 0;
					break;
				}
			}
		}
		// Figure out which socket the received data came from.
		UTcpipConnection* Connection = NULL;
		if( GetServerConnection() && IpMatches(GetServerConnection()->RemoteAddr,FromAddr) )
			Connection = GetServerConnection();
		for( INT i=0; i<ClientConnections.Num() && !Connection; i++ )
			if( IpMatches( ((UTcpipConnection*)ClientConnections(i))->RemoteAddr, FromAddr ) )
				Connection = (UTcpipConnection*)ClientConnections(i);

		if( Size==SOCKET_ERROR )
		{
			if( Connection )
			{
				if( Connection != GetServerConnection() )
				{
					// We received an ICMP port unreachable from the client, meaning the client is no longer running the game
					// (or someone is trying to perform a DoS attack on the client)

					// rcg08182002 Some buggy firewalls get occasional ICMP port
					// unreachable messages from legitimate players. Still, this code
					// will drop them unceremoniously, so there's an option in the .INI
					// file for servers with such flakey connections to let these
					// players slide...which means if the client's game crashes, they
					// might get flooded to some degree with packets until they timeout.
					// Either way, this should close up the usual DoS attacks.
					if ((Connection->State != USOCK_Open) || (!AllowPlayerPortUnreach))
					{
						if (LogPortUnreach)
							debugf( TEXT("Received ICMP port unreachable from client %s:%d.  Disconnecting."), *IpString(FromAddr.sin_addr), ntohs(FromAddr.sin_port) );
						delete Connection;
					}
				}
			}
			else
			{
				if (LogPortUnreach)
					debugf( TEXT("Received ICMP port unreachable from %s:%d.  No matching connection found."), *IpString(FromAddr.sin_addr), ntohs(FromAddr.sin_port) );
			}
		}
		else
		{
			// Go through existing connection list and see how many connections for this IP we have opened in the last minute.
			if( MaxConnPerIPPerMinute == 0 )
				MaxConnPerIPPerMinute = 5;
			INT SameIPCount=0;
			INT SameIPRangeCount = 0;
			if ( LimitConnPerIPRangePerMinute && (ClientConnections.Num() > 32) )
			{ 
			    for( INT i=0; i<ClientConnections.Num() && !Connection; i++ )
			    {
				    // prevent DOS attacks on subnets
				    // count connects from same subnet.  Don't allow more than 32 per minute, since that's how many players we support on a server
				    if( IpAddressRangeMatches( ((UTcpipConnection*)ClientConnections(i))->RemoteAddr, FromAddr ) && ((UTcpipConnection*)ClientConnections(i))->OpenedTime > (GCurrentTime - 60.0) )
				    {
					    SameIPRangeCount++;
					    if( IpAddressMatches( ((UTcpipConnection*)ClientConnections(i))->RemoteAddr, FromAddr ) )
						    SameIPCount++;
				    }
			    }
			}
			else
			{
			    for( INT i=0; i<ClientConnections.Num() && !Connection; i++ )
				    if( IpAddressMatches( ((UTcpipConnection*)ClientConnections(i))->RemoteAddr, FromAddr ) && ((UTcpipConnection*)ClientConnections(i))->OpenedTime > (GCurrentTime - 60.0) )
					    SameIPCount++;
			}

			if( MaxConnPerIPPerMinute<0 || ((SameIPCount < MaxConnPerIPPerMinute) && (SameIPRangeCount < 32)) )	// below 0: no limit
			{
				// If we didn't find a client connection, maybe create a new one.
				if( !Connection && Notify->NotifyAcceptingConnection()==ACCEPTC_Accept )
				{
					Connection = new UTcpipConnection( Socket, this, FromAddr, USOCK_Open, 0, FURL() );
					Connection->URL.Host = IpString(FromAddr.sin_addr);
					Notify->NotifyAcceptedConnection( Connection );
					ClientConnections.AddItem( Connection );
				}

	unclock(TCPNetDriverTime);
				// Send the packet to the connection for processing.
				if( Connection )
					Connection->ReceivedRawPacket( Data, Size );
	clock(TCPNetDriverTime);
			}
			else
			if( LogMaxConnPerIPPerMin )
				debugf( TEXT("More than %d logins per minute for %s.  Ignoring."), MaxConnPerIPPerMinute, *IpString(FromAddr.sin_addr) );
		}
	}
	unclock(TCPNetDriverTime);
	//if ( TCPNetDriverTime * GSecondsPerCycle * 1000.f > 1.f )
	//		debugf(TEXT("TCPNetDriver %01.4f"), TCPNetDriverTime * GSecondsPerCycle * 1000.f);

	unguard;
}

FString UTcpNetDriver::LowLevelGetNetworkNumber()
{
	guard(UTcpNetDriver::LowLevelGetNetworkNumber);
	return IpString(LocalAddr.sin_addr);
	unguard;
}

void UTcpNetDriver::LowLevelDestroy()
{
	guard(UTcpNetDriver::LowLevelDestroy);

	// Close the socket.
	if( Socket )
	{
		if( closesocket(Socket) )
			debugf( NAME_Exit, TEXT("TcpNetDriver: Socket close error (%i)"), WSAGetLastError() );
		Socket=NULL;
		debugf( NAME_Exit, TEXT("Socket shut down") );
	}

	unguard;
}

// UTcpNetDriver interface.
UBOOL UTcpNetDriver::InitBase( UBOOL Connect, FNetworkNotify* InNotify, FURL& URL, FString& Error )
{
	guard(UTcpNetDriver::UTcpNetDriver);

	// Init WSA.
	if( !InitSockets( Error ) )
		return 0;

	// Create UDP socket and enable broadcasting.
	Socket = socket( AF_INET, SOCK_DGRAM, IPPROTO_UDP );
	if( Socket == INVALID_SOCKET )
	{
		Socket = 0;
		Error = FString::Printf( TEXT("TcpNetDriver: socket failed (%i)"), SocketError() );
		return 0;
	}
	UBOOL TrueBuffer=1;
	if( setsockopt( Socket, SOL_SOCKET, SO_BROADCAST, (char*)&TrueBuffer, sizeof(TrueBuffer) ) )
	{
		Error = FString::Printf( TEXT("%s: setsockopt SO_BROADCAST failed (%i)"), SOCKET_API, SocketError() );
		return 0;
	}
	// Without this for a client: two of them on one machine would share a port, and each miss packets.
	if( !Connect && !SetSocketReuseAddr( Socket ) )
		debugf(TEXT("setsockopt with SO_REUSEADDR failed"));

	if( !SetSocketRecvErr( Socket ) )
		debugf(TEXT("setsockopt with IP_RECVERR failed"));

    // Increase socket queue size, because we are polling rather than threading
	// and thus we rely on Windows Sockets to buffer a lot of data on the server.
	INT RecvSize = Connect ? 0x8000 : 0x20000, SizeSize=sizeof(RecvSize);
	INT SendSize = Connect ? 0x8000 : 0x20000;
	setsockopt( Socket, SOL_SOCKET, SO_RCVBUF, (char*)&RecvSize, SizeSize );
	getsockopt( Socket, SOL_SOCKET, SO_RCVBUF, (char*)&RecvSize, GCC_OPT_INT_CAST &SizeSize );
	setsockopt( Socket, SOL_SOCKET, SO_SNDBUF, (char*)&SendSize, SizeSize );
	getsockopt( Socket, SOL_SOCKET, SO_SNDBUF, (char*)&SendSize, GCC_OPT_INT_CAST &SizeSize );
	debugf( NAME_Init, TEXT("%s: Socket queue %i / %i"), SOCKET_API, RecvSize, SendSize );

	// Bind socket to our port.
	LocalAddr.sin_family    = AF_INET;
	LocalAddr.sin_addr		= getlocalbindaddr( *GLog );
	LocalAddr.sin_port      = 0;
	UBOOL HardcodedPort     = 0;
	if( !Connect )
	{
		// Init as a server.
		HardcodedPort = Parse( appCmdLine(), TEXT("PORT="), URL.Port );
		LocalAddr.sin_port = htons(URL.Port);
	}

	INT AttemptPort = ntohs(LocalAddr.sin_port);
	INT boundport   = bindnextport( Socket, &LocalAddr, HardcodedPort ? 1 : 20, 1 );
	if( boundport==0 )
	{
		Error = FString::Printf( TEXT("%s: binding to port %i failed (%i)"), SOCKET_API, AttemptPort, SocketError() );
		return 0;
	}
	if( !SetNonBlocking( Socket ) )
	{
		Error = FString::Printf( TEXT("%s: SetNonBlocking failed (%i)"), SOCKET_API, SocketError() );
		return 0;
	}

	// Success.
	return 1;
	unguard;
}

UTcpipConnection* UTcpNetDriver::GetServerConnection() 
{
	return (UTcpipConnection*)ServerConnection;
}

//
// Return the NetDriver's socket.  For master server NAT socket opening purposes.
//
FSocketData UTcpNetDriver::GetSocketData()
{
	FSocketData Result;
	Result.Socket = Socket;
	Result.UpdateFromSocket();
	return Result;
}

void UTcpNetDriver::StaticConstructor()
{
	guard(UTcpNetDriver::StaticConstructor);
	new(GetClass(),TEXT("AllowPlayerPortUnreach"),	RF_Public)UBoolProperty (CPP_PROPERTY(AllowPlayerPortUnreach), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("LogPortUnreach"),			RF_Public)UBoolProperty (CPP_PROPERTY(LogPortUnreach        ), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("MaxConnPerIPPerMinute"),	RF_Public)UIntProperty  (CPP_PROPERTY(MaxConnPerIPPerMinute ), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("LogMaxConnPerIPPerMin"),	RF_Public)UBoolProperty (CPP_PROPERTY(LogMaxConnPerIPPerMin ), TEXT("Client"), CPF_Config );
	new(GetClass(),TEXT("LimitConnPerIPRangePerMinute"),	RF_Public)UBoolProperty  (CPP_PROPERTY(LimitConnPerIPRangePerMinute ), TEXT("Client"), CPF_Config );
	unguard;
}

IMPLEMENT_CLASS(UTcpNetDriver);

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

