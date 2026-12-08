This project has been created as part of the 42 curriculum by diespino, dortega-, dmendoza.

ft_irc
Description

ft_irc is an IRC server written from scratch in C++98. Real IRC clients can connect to it, authenticate with a password, choose a nickname and a username, join channels, exchange public and private messages, and manage channels with the operator commands KICK, INVITE, TOPIC and MODE.

The server runs as a single process with one poll() loop that handles every connection, the listening socket included. No call to accept, recv or send is made without poll() first reporting the descriptor as ready, and every socket is non-blocking.

Our reference client is WeeChat. HexChat and nc were also used for testing.

Supported commands
Command	Description
CAP	Capability negotiation (the server offers none)
PASS	Connection password, required before registration completes
NICK	Set or change the nickname (RFC 2812 rules, max 9 characters)
USER	Set the username and real name
PING / PONG	Keep-alive and lag measurement
QUIT	Leave the server; other users are notified
PRIVMSG	Message a channel or a user (comma-separated targets allowed)
JOIN	Join or create a channel (keys supported, JOIN 0 leaves all)
PART	Leave a channel
TOPIC	View or change a channel topic
INVITE	Invite a user to a channel
KICK	Remove a user from a channel (operators only)
MODE	Channel modes i, t, k, o, l
Channel modes
+i / -i: invite-only channel
+t / -t: only operators can change the topic
+k <key> / -k <key>: channel key (password)
+o <nick> / -o <nick>: give or take operator privilege
+l <limit> / -l: user limit

The first user to join a channel becomes its operator. A channel is deleted when its last member leaves.

Technical choices
Single poll() loop. One std::vector<pollfd> holds the listener and every client. POLLOUT is enabled only while a client has data waiting to be sent, so the server uses no CPU while idle.
Per-client buffers. Incoming data is accumulated until a full line (\r\n, or \n for nc) is available, so commands split across several packets are rebuilt correctly. Lines longer than 512 bytes (the RFC limit) disconnect the client.
Buffered output. Replies are queued in the client's output buffer and sent when poll() allows it; partial sends keep the remaining bytes.
Deferred disconnection. QUIT and a wrong password queue a final message, and the socket is closed only after that message is sent.
Clean disconnects. Every disconnection, expected or not, goes through one function that notifies the other users with a QUIT message and removes the client from all channels.
Signals. SIGINT and SIGQUIT stop the loop cleanly so all memory and descriptors are released; SIGPIPE is ignored.
Case-insensitive names. Nicknames and channel names are compared case-insensitively, and displayed as their creator wrote them.
Instructions
Requirements
A C++ compiler supporting C++98 (c++)
make
An IRC client (WeeChat recommended) or nc
Build
sh
make        # build ircserv
make clean  # remove object files
make fclean # remove object files and the binary
make re     # rebuild from scratch
Run
sh
./ircserv <port> <password>
port: the port to listen on (1 to 65535; values above 1023 do not need root)
password: the password clients must give with PASS (cannot be empty)

Example:

sh
./ircserv 6667 hello
Connect with WeeChat
/server add ircserv 127.0.0.1/6667 -notls -password=hello
/connect ircserv

-notls is required: the server uses plain TCP. If WeeChat runs inside a rootless Docker container, use the machine's address from hostname -I instead of 127.0.0.1.

Connect with nc
sh
nc -C 127.0.0.1 6667
PASS hello
NICK dani
USER dani 0 * :Dani
JOIN #general
PRIVMSG #general :Hello, world!

-C makes nc send \r\n line endings, as IRC expects.

Resources
RFC 1459: Internet Relay Chat Protocol
RFC 2812: Internet Relay Chat: Client Protocol
Modern IRC Client Protocol
Beej's Guide to Network Programming
Linux manual pages: socket(2), bind(2), listen(2), accept(2), poll(2), recv(2), send(2), fcntl(2), signal(2)
WeeChat user's guide
Use of AI

We used Claude (Anthropic) as a learning and review tool, for these tasks and parts of the project:

Learning (networking core, Server.cpp): explanations of sockets, poll(), non-blocking I/O and input/output buffering while we designed and wrote the server loop, Client and Channel.
Code review and fixes: reviewing the finished code, pointing out bugs and proposing fixes, which we reviewed, integrated and tested ourselves.
Protocol details: checking numeric reply codes and message formats against the RFCs.
Documentation: helping draft this README.

Every part of the code was reviewed and tested by the team members named above, who can explain all of it.