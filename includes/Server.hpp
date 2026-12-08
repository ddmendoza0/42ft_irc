// Server.hpp
#pragma once

#include <map>
#include <new>
#include <poll.h>
#include <string>
#include <vector>
#include <cctype>
#include <fcntl.h>
#include <cstring>
#include <csignal>
#include <unistd.h>
#include <iostream>
#include <stdexcept>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include <sstream> //temporary for testing

#include "Client.hpp"
#include "Channel.hpp"

// ERR_CLIENT
#define ERR_NONICKNAMEGIVEN	"No nickname given"//				431
#define ERR_ERRONEUSNICKNAME	"Erroneous nickname"//				432
#define ERR_NICKNAMEINUSE	"Nickname is already in use"//			433
#define ERR_NOTREGISTERED	"You have not registered"//			451
#define ERR_PASSWDMISMATCH	"Password incorrect"//				464

// ERR_CMD
#define ERR_UNKNOWNCOMMAND	"Unknown command"//				421
#define ERR_ALREADYREGISTRED	"Unauthorized command (already registered)"//	462
#define ERR_NEEDMOREPARAMS	"Not enough parameters"//			461

// ERR_PRIVMSG
#define ERR_NORECIPIENT		"No recipient given (PRIVMSG)"//		411
#define ERR_NOTEXTTOSEND	"No text to send"//				412
#define ERR_CANNOTSENDTOCHAN	"Cannot send to channel"//			404

// ERR_CHANNEL
#define RPL_NOTOPIC		"No topic is set"//				331
#define RPL_ENDOFNAMES		"End of NAMES list"//				366
#define ERR_NOSUCHNICK		"No such nick/channel"//			401
#define ERR_NOSUCHCHANNEL 	"No such channel"// 				403
#define ERR_USERNOTINCHANNEL	"They aren't on that channel"//			441
#define ERR_NOTONCHANNEL  	"You're not on that channel"//			442
#define ERR_USERONCHANNEL	"is already on channel"//			443
#define ERR_CHANNELISFULL 	"Cannot join channel (+l)"//			471
#define ERR_UNKNOWNMODE		"is unknown mode char to me for "//		472
#define ERR_INVITEONLYCHAN	"Cannot join channel (+i)"//			473
#define ERR_BADCHANNELKEY	"Cannot join channel (+k)"//			475
#define ERR_CHANOPRIVSNEEDED	"You're not channel operator"//			482

extern volatile sig_atomic_t g_run;

struct parsedCmd {

	std::string		 cmd;
	std::vector<std::string> params;
};

class Server {

    private:
        int                             _port;
        std::string                     _pwd;
        int                             _listenFd;
        std::vector<pollfd>             _pfds;
        std::map<int, Client*>          _clients;
        std::map<std::string, Channel*> _channels;

        Server(const Server& other);
        Server& operator=(const Server& other);

        void    acceptClient(void);
        bool    readFromClient(size_t i);
        void    removeClient(size_t i);
	void	deleteChannel(const std::string& name);
	void	leaveAllChans(Client& client);
        bool    writeToClient(size_t i);
        void    setPollOut(int fd, bool on);
        bool    checkDisconnect(size_t i);
        void    broadcast(Channel& chan, const std::string& msg, int exceptFd);

        Channel*    getChannel(const std::string& name);
        Channel*    createChannel(const std::string& name);
        Client*     getClientByNick(const std::string& nick);

        std::string toLower( const std::string& s );

//	CMDs
	std::string	clientPrefix(Client& client);
	void		welcomeMsg(Client& client, Channel* chan);
	void		handleCommand(Client& client, const std::string& line);
	parsedCmd	parseCommand(const std::string &line);

//	CLIENT
        void		handlePass(Client& client, parsedCmd& cmd);
        void		handleNick(Client& client, parsedCmd& cmd);
	void		handleUser(Client& client, parsedCmd& cmd);
	void		handlePrivmsg(Client& client, const parsedCmd& cmd);
	void		handleQuit(Client& client, const parsedCmd& cmd);
        void		handlePing(Client& client, const parsedCmd& cmd);
        void		handleCap(Client& client, const parsedCmd& cmd);
	void		checkRegistration(Client& client);
	bool		isValidNick(const std::string& nick);

//	CHANNEL
	void		handleJoin(Client& client, const parsedCmd& cmd);
	void		handlePart(Client& client, const parsedCmd& cmd);
	void		handleTopic(Client& client, const parsedCmd& cmd);
	void		handleInvite(Client& client, const parsedCmd& cmd);
	void		handleKick(Client& client, const parsedCmd& cmd);
	void		handleMode(Client& client, const parsedCmd& cmd);

//	ERR
	void		ErrNick(Client& client, int code, const std::string& new_nick);
	void		ErrClient(Client& client, int code, const std::string& msg);
	void		ErrCmd(Client& client, int code, std::string cmd, const std::string& msg);
	void		ErrChannel(Client& client, std::string chan, int code, const std::string& msg);
	void		ErrMode(Client& client, std::string chan, char c);
	void		ErrClientChannel(Client& client, const std::string& chan, const std::string& arg, int code);

    public:
        Server(int port, const std::string& pwd);
        ~Server(void);

        void    init(void);
        void    run(void);
        void    reply(Client& client, const std::string& msg);


};

// signals handling
void signalHandler( int sig );
