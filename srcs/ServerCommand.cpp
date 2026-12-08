/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   ServerCommand.cpp                                  :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: diespino <diespino@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/11/03 18:51:17 by diespino          #+#    #+#             */
/*   Updated: 2026/12/06 20:14:48 by diespino         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Server.hpp"

std::string	Server::clientPrefix(Client& client) {

	std::ostringstream      prefix;

	prefix << ":" << client.getNick() << "!" << client.getUser() << "@" << client.getHostname();
	return (prefix.str());
}

void	Server::welcomeMsg(Client& client, Channel* chan) {

	std::ostringstream	msg;

	msg << clientPrefix(client) << " JOIN " << chan->getName();
	broadcast( *chan, msg.str(), -1 );

	if (chan->hasTopic())
		ErrChannel(client, chan->getName(), 332, chan->getTopic());
	else
		ErrChannel(client, chan->getName(), 331, RPL_NOTOPIC);
	
	std::ostringstream      names;
	const std::set<int>&	members = chan->getMembers();
	for (std::set<int>::const_iterator it = members.begin();
			it != members.end(); it++)
	{
		std::map<int, Client*>::iterator clientIt = _clients.find(*it);
		if (clientIt == _clients.end())
			continue ;
		Client* member = clientIt->second;
		if (chan->isOperator(*it))
			names << "@";
		names << member->getNick() << " ";
	}
	ErrChannel(client, chan->getName(), 353, names.str());
	ErrChannel(client, chan->getName(), 366, RPL_ENDOFNAMES);
}

static bool	isNickSpecial(char c)
{
	return (std::string("[]\\`_^{|}").find(c) != std::string::npos);
}

bool Server::isValidNick(const std::string& nick)
{
	if ( nick.empty() || nick.size() > 9 )
		return ( false );

	unsigned char first = static_cast<unsigned char>(nick[0]);
	if (!std::isalpha(first) && !isNickSpecial(nick[0]))
		return ( false );

	for (size_t i = 1; i < nick.size(); i++)
	{
		unsigned char c = static_cast<unsigned char>(nick[i]);
		if (!std::isalnum(c) && !isNickSpecial(nick[i]) && nick[i] != '-')
			return ( false );
	}
	
	return ( true );
}

void Server::checkRegistration(Client& client)
{
	if (!client.isRegistered() && client.isPassOk() 
		&& !client.getNick().empty() && !client.getUser().empty())
	{
		client.setRegistered(true);

		std::string nick = client.getNick();
		std::string user = client.getUser();
		std::string host = client.getHostname();

		reply(client, ":irc.serv 001 " + nick + " :Welcome to the Internet Relay Network " + nick + "!" + user + "@" + host);
		reply(client, ":irc.serv 002 " + nick + " :Your host is irc.serv, running version 1.0");
		reply(client, ":irc.serv 003 " + nick + " :This server was created today");
		reply(client, ":irc.serv 004 " + nick + " irc.serv 1.0 o itkol");
	}
}

void Server::handleUser(Client& client, parsedCmd& cmd)
{
	if (client.isRegistered())
	{
		ErrClient(client, 462, ERR_ALREADYREGISTRED);
		return ;
	}
	if (cmd.params.size() != 4 || cmd.params[0].empty() || cmd.params[3].empty())
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}

	client.setUser(cmd.params[0]);
	client.setRealname(cmd.params[3]);

	checkRegistration(client);
}

void Server::handleNick(Client& client, parsedCmd& cmd)
{
	if (cmd.params.empty() || cmd.params[0].empty())
	{
		ErrClient(client, 431, ERR_NONICKNAMEGIVEN);
		return ;
	}

	std::string newNick = cmd.params[0];

	if (!isValidNick(newNick))
	{
		ErrNick(client, 432, newNick);
		return ;
	}

	Client* existing = getClientByNick(newNick);
	
	if (existing != NULL && existing->getFd() != client.getFd())
	{
		ErrNick(client, 433, newNick);
		return ;
	}

	if (client.getNick() == newNick)
		return ;

	std::string msg = clientPrefix(client) + " NICK :" + newNick;
	client.setNick(newNick);

	if (client.isRegistered())
	{
		reply(client, msg);

		std::set<int> notifiedFds;
		notifiedFds.insert(client.getFd());

		for (std::map<std::string, Channel*>::iterator chit = _channels.begin();
				chit != _channels.end(); ++chit)
		{
			Channel* chan = chit->second;
			if (!chan->isMember(client.getFd()))
				continue ;

			const std::set<int>& members = chan->getMembers();
			for (std::set<int>::const_iterator mit = members.begin();
					mit != members.end(); ++mit)
			{
				if (notifiedFds.find(*mit) != notifiedFds.end())
					continue ;
				std::map<int, Client*>::iterator cit = _clients.find(*mit);
				if (cit != _clients.end())
				{
					reply(*(cit->second), msg);
					notifiedFds.insert(*mit);
				}
			}
		}
	}
	else
		checkRegistration(client);
}

void Server::handlePass(Client& client, parsedCmd& cmd)
{
	if (client.isRegistered() || client.isPassOk())
	{
		ErrClient(client, 462, ERR_ALREADYREGISTRED);
		return ;
	}

	if (cmd.params.empty() || cmd.params[0].empty())
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}

	if (cmd.params[0] == _pwd)
	{
		client.setPassOk(true);
		checkRegistration(client);
	}
	else
	{
		ErrClient(client, 464, ERR_PASSWDMISMATCH);
		client.markForDisconnect();
	}
}

void	Server::handlePrivmsg(Client& client, const parsedCmd& cmd)
{
	if (!client.isRegistered())
	{
		ErrClient(client, 451, ERR_NOTREGISTERED);
		return ;
	}
	if (cmd.params.empty() || cmd.params[0].empty())
	{
		ErrClient(client, 411, ERR_NORECIPIENT);
		return ;
	}
	if (cmd.params.size() < 2 || cmd.params[1].empty())
	{
		ErrClient(client, 412, ERR_NOTEXTTOSEND);
		return ;
	}

	std::istringstream	targets(cmd.params[0]);
	std::string		target;
	const std::string&	text = cmd.params[1];

	while (std::getline(targets, target, ','))
	{
		if (target.empty())
			continue ;
		if (target[0] == '#')
		{
			Channel* chan = getChannel(target);
			if (chan == NULL)
			{
				ErrCmd(client, 403, target, ERR_NOSUCHCHANNEL);
				continue ;
			}
			if (!chan->isMember(client.getFd()))
			{
				ErrChannel(client, chan->getName(), 404, ERR_CANNOTSENDTOCHAN);
				continue ;
			}
			std::string msg = clientPrefix(client) + " PRIVMSG " + chan->getName() + " :" + text;
			broadcast(*chan, msg, client.getFd());
		}
		else
		{
			Client* dest = getClientByNick(target);
			if (dest == NULL)
			{
				ErrCmd(client, 401, target, ERR_NOSUCHNICK);
				continue ;
			}
			std::string msg = clientPrefix(client) + " PRIVMSG " + dest->getNick() + " :" + text;
			reply(*dest, msg);
		}
	}
}

void	Server::handleQuit(Client& client, const parsedCmd& cmd)
{
	std::string reason = "Client Quit";
	if (!cmd.params.empty() && !cmd.params[0].empty())
		reason = cmd.params[0];

	client.setQuitReason(reason);
	reply(client, "ERROR :Closing link: " + client.getHostname() + " (" + reason + ")");
	client.markForDisconnect();
}

void	Server::handlePing(Client& client, const parsedCmd& cmd)
{
	if (cmd.params.empty() || cmd.params[0].empty())
	{
		ErrClient(client, 409, "No origin specified");
		return ;
	}
	reply(client, ":irc.serv PONG irc.serv :" + cmd.params[0]);
}

void	Server::handleCap(Client& client, const parsedCmd& cmd)
{
	if (cmd.params.empty())
		return ;

	std::string	nick = client.getNick().empty() ? "*" : client.getNick();
	std::string	sub = cmd.params[0];

	for (size_t i = 0; i < sub.size(); i++)
		sub[i] = std::toupper(static_cast<unsigned char>(sub[i]));

	if (sub == "LS")
		reply(client, ":irc.serv CAP " + nick + " LS :");
	else if (sub == "REQ" && cmd.params.size() > 1)
		reply(client, ":irc.serv CAP " + nick + " NAK :" + cmd.params[1]);
}

void	Server::handleJoin(Client& client, const parsedCmd& cmd) {

	if (!client.isRegistered())
	{
		ErrClient(client, 451, ERR_NOTREGISTERED);
		return ;
	}
	if (cmd.params.empty() || cmd.params[0].empty() || cmd.params.size() > 2)
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}
	if (cmd.params[0].size() == 1 && cmd.params[0] == "0")
	{
		leaveAllChans(client);
		return ;
	}

	std::vector<std::string>	chan_name;
	std::vector<std::string>	key;
	std::size_t			start = 0;

	for (std::size_t i = 0; i < cmd.params[0].size(); i++)
	{
		if (cmd.params[0][i] == ',')
		{
			chan_name.push_back(cmd.params[0].substr(start, i - start));
			start = i + 1;
		}
	}
	chan_name.push_back(cmd.params[0].substr(start));

	if (cmd.params.size() > 1)
	{
		start = 0;
		for (std::size_t i = 0; i < cmd.params[1].size(); i++)
		{
			if (cmd.params[1][i] == ',')
			{
				key.push_back(cmd.params[1].substr(start, i - start));
				start = i + 1;
			}
		}
		key.push_back(cmd.params[1].substr(start));
	}

	for (std::size_t i = 0; i < chan_name.size(); i++)
	{
		if (chan_name[i].empty() || chan_name[i].size() < 2 || chan_name[i][0] != '#')
		{
			ErrChannel(client, chan_name[i], 403, ERR_NOSUCHCHANNEL);
			continue ;
		}

		Channel* chan = getChannel(chan_name[i]);

		if (chan != NULL && chan->isMember(client.getFd()))
			continue ;
		if ( chan == NULL )
		{
			chan = createChannel(chan_name[i]);
			if (chan == NULL)
				continue ;
	
			chan->addMember(client.getFd());
			chan->addOperator(client.getFd());
			welcomeMsg(client, chan);
			continue ;
		}
		if (chan->hasKey() && (i >= key.size() || key[i] != chan->getKey()))
		{
			ErrChannel(client, chan->getName(), 475, ERR_BADCHANNELKEY);
			continue ;
		}
		if (chan->isInviteOnly() && !chan->isInvited(client.getFd()))
		{
			ErrChannel(client, chan->getName(), 473, ERR_INVITEONLYCHAN);
			continue ;
		}
		if (chan->getLimit() != 0 && chan->memberCount() >= chan->getLimit())
		{
			ErrChannel(client, chan->getName(), 471, ERR_CHANNELISFULL);
			continue ;
		}
		if (!chan->isMember(client.getFd()))
		{
			chan->addMember(client.getFd());
			welcomeMsg(client, chan);
		}
		if (chan->isInvited(client.getFd()))
			chan->removeInvite(client.getFd());
	}
}

void	Server::handlePart(Client& client, const parsedCmd& cmd) {

	if (!client.isRegistered())
	{
		ErrClient(client, 451, ERR_NOTREGISTERED);
		return ;
	}
	if (cmd.params.size() > 2 || cmd.params.size() < 1 || cmd.params[0].empty())
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}

	std::vector<std::string>	chan_name;
	std::size_t			start = 0;

	for (std::size_t i = 0; i < cmd.params[0].size(); i++)
	{
		if (cmd.params[0][i] == ',')
		{
			chan_name.push_back(cmd.params[0].substr(start, i - start));
			start = i + 1;
		}
	}
	chan_name.push_back(cmd.params[0].substr(start));
	
	for (std::size_t i = 0; i < chan_name.size(); i++)
	{
		if (chan_name[i].empty() || chan_name[i].size() < 2 || chan_name[i][0] != '#')
		{
			ErrChannel(client, chan_name[i], 403, ERR_NOSUCHCHANNEL);
			continue ;
		}

		Channel* chan = getChannel(chan_name[i]);

		if (chan == NULL)
		{
			ErrChannel(client, chan_name[i], 403, ERR_NOSUCHCHANNEL);
			continue ;
		}
		if (!chan->isMember(client.getFd()))
		{
			ErrChannel(client, chan_name[i], 442, ERR_NOTONCHANNEL);
			continue ;
		}

		std::ostringstream	msg;

		msg << clientPrefix(client) << " PART " << chan->getName();

		if (cmd.params.size() == 2 && !cmd.params[1].empty())
			msg << " :" << cmd.params[1];
		broadcast( *chan, msg.str(), -1 );

		chan->removeMember(client.getFd());
		deleteChannel(chan->getName());
	}
}

void	Server::handleInvite(Client& client, const parsedCmd& cmd) {

	if (!client.isRegistered())
	{
		ErrClient(client, 451, ERR_NOTREGISTERED);
		return ;
	}
	if (cmd.params.size() != 2 || cmd.params[0].empty() || cmd.params[1].empty())
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}
	if (cmd.params[1].size() < 2 || cmd.params[1][0] != '#')
	{
		ErrChannel(client, cmd.params[1], 403, ERR_NOSUCHCHANNEL);
		return ;
	}

	Channel* chan = getChannel(cmd.params[1]);
	
	if (chan == NULL)
	{
		ErrChannel(client, cmd.params[1], 403, ERR_NOSUCHCHANNEL);
		return ;
	}
	if (!chan->isMember(client.getFd()))
	{
		ErrChannel(client, cmd.params[1], 442, ERR_NOTONCHANNEL);
		return ;
	}
	if (chan->isInviteOnly() && !chan->isOperator(client.getFd()))
	{
		ErrChannel(client, chan->getName(), 482, ERR_CHANOPRIVSNEEDED);
		return ;
	}

	Client*	target = getClientByNick(cmd.params[0]);
	
	if (target == NULL)
	{
		ErrCmd(client, 401, cmd.params[0], ERR_NOSUCHNICK);
		return ;
	}
	if (chan->isMember(target->getFd()))
	{
		ErrClientChannel(client, chan->getName(), cmd.params[0], 443);
		return ;
	}
	
	chan->addInvite(target->getFd());
	
	std::ostringstream	target_msg;
	std::ostringstream	msg;
	
	target_msg << clientPrefix(client) << " INVITE "
		<< target->getNick() << " " << chan->getName();

	msg << ":irc.serv 341 " << client.getNick() << " "
		<< target->getNick() << " " << chan->getName();

	reply(*target, target_msg.str());
	reply(client, msg.str());
}

void	Server::handleKick(Client& client, const parsedCmd& cmd) {

	if (!client.isRegistered())
	{
		ErrClient(client, 451, ERR_NOTREGISTERED);
		return ;
	}
	if (cmd.params.size() > 3 || cmd.params.size() < 2 || cmd.params[0].empty() || cmd.params[1].empty())
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}
	if (cmd.params[0].size() < 2 || cmd.params[0][0] != '#')
	{
		ErrChannel(client, cmd.params[0], 403, ERR_NOSUCHCHANNEL);
		return ;
	}
	
	Channel* chan = getChannel(cmd.params[0]);

	if (chan == NULL)
	{
		ErrChannel(client, cmd.params[0], 403, ERR_NOSUCHCHANNEL);
		return ;
	}
	if (!chan->isMember(client.getFd()))
	{
		ErrChannel(client, cmd.params[0], 442, ERR_NOTONCHANNEL);
		return ;
	}
	if (!chan->isOperator(client.getFd()))
	{
		ErrChannel(client, chan->getName(), 482, ERR_CHANOPRIVSNEEDED);
		return ;
	}

	std::vector<std::string>	users;
	std::size_t			start = 0;

	for (std::size_t i = 0; i < cmd.params[1].size(); i++)
	{
		if (cmd.params[1][i] == ',')
		{
			users.push_back(cmd.params[1].substr(start, i - start));
			start = i + 1;
		}
	}
	users.push_back(cmd.params[1].substr(start));

	for (std::size_t i = 0; i < users.size(); i++)
	{
		if (users[i].empty())
			continue ;
			
		Client*	target = getClientByNick(users[i]);
	
		if (target == NULL)
		{
			ErrCmd(client, 401, users[i], ERR_NOSUCHNICK);
			continue ;
		}
		if (!chan->isMember(target->getFd()))
		{
			ErrClientChannel(client, chan->getName(), users[i], 441);
			continue ;
		}

		std::ostringstream	msg;

		msg << clientPrefix(client) << " KICK " << chan->getName() << " " << target->getNick();

		if (cmd.params.size() == 3 && !cmd.params[2].empty())
			msg << " :" << cmd.params[2];
		broadcast( *chan, msg.str(), -1 );

		chan->removeMember(target->getFd());

		if (!chan->isMember(client.getFd()))
			break;
	}
	deleteChannel(chan->getName());
}

void	Server::handleTopic(Client& client, const parsedCmd& cmd) {

	if (!client.isRegistered())
	{
		ErrClient(client, 451, ERR_NOTREGISTERED);
		return ;
	}
	if (cmd.params.empty() || cmd.params[0].empty() || cmd.params.size() > 2)
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}
	if (cmd.params[0].size() < 2 || cmd.params[0][0] != '#')
	{
		ErrChannel(client, cmd.params[0], 403, ERR_NOSUCHCHANNEL);
		return ;
	}

	Channel* chan = getChannel(cmd.params[0]);
	
	if (chan == NULL)
	{
		ErrChannel(client, cmd.params[0], 403, ERR_NOSUCHCHANNEL);
		return ;
	}
	if (!chan->isMember(client.getFd()))
	{
		ErrChannel(client, cmd.params[0], 442, ERR_NOTONCHANNEL);
		return ;
	}
	if (cmd.params.size() == 1)
	{
		if (chan->hasTopic())
		{
			ErrChannel(client, chan->getName(), 332, chan->getTopic());
			return ;
		}
		ErrChannel(client, chan->getName(), 331, RPL_NOTOPIC);
		return ;
	}
	if (cmd.params.size() == 2)
	{
		if (chan->isTopicRestricted() && !chan->isOperator(client.getFd()))
		{
			ErrChannel(client, chan->getName(), 482, ERR_CHANOPRIVSNEEDED);
			return ;
		}
		std::ostringstream	msg;

		chan->setTopic(cmd.params[1]);

		msg << clientPrefix(client) << " TOPIC " << chan->getName() << " :" << chan->getTopic();
		broadcast( *chan, msg.str(), -1 );
		return ;
	}
}

void	Server::handleMode(Client& client, const parsedCmd& cmd) {

	if (!client.isRegistered())
	{
		ErrClient(client, 451, ERR_NOTREGISTERED);
		return ;
	}
	if (cmd.params.empty() || cmd.params[0].empty())
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}
	if (cmd.params[0].size() < 2 || cmd.params[0][0] != '#')
	{
		ErrChannel(client, cmd.params[0], 403, ERR_NOSUCHCHANNEL);
		return ;
	}

	Channel* chan = getChannel(cmd.params[0]);
	
	if (chan == NULL)
	{
		ErrChannel(client, cmd.params[0], 403, ERR_NOSUCHCHANNEL);
		return ;
	}
	if (!chan->isMember(client.getFd()))
	{
		ErrChannel(client, cmd.params[0], 442, ERR_NOTONCHANNEL);
		return ;
	}
	if (cmd.params.size() == 1)
	{
		std::stringstream	msg;
		std::string		nick = client.getNick();

		if (nick.empty())
			nick = '*';
		msg << ":irc.serv 324 " << nick << " " << chan->getName() << " +";

		if (chan->isInviteOnly())
			msg << "i";
		if (chan->isTopicRestricted())
			msg << "t";
		if (chan->hasKey())
			msg << "k";
		if (chan->getLimit() != 0)
			msg << "l " << chan->getLimit();

		reply(client, msg.str());
		return ;
	}

	if (!chan->isOperator(client.getFd()))
	{
		ErrChannel(client, chan->getName(), 482, ERR_CHANOPRIVSNEEDED);
		return ;
	}
	if (cmd.params[1].empty() || (cmd.params[1][0] != '+' && cmd.params[1][0] != '-'))
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}
	if (cmd.params[1] == "+" || cmd.params[1] == "-")
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}

	size_t	param_indx = 2;
	size_t	mode_count = 0;
	bool	op = true;
	bool	lastWasSign = false;

	for (size_t i = 0; i < cmd.params[1].size(); i++)
	{
		char mode = cmd.params[1][i];

		if (mode == '+' || mode == '-')
		{
			if (lastWasSign)
			{
				ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
				return ;
			}
			lastWasSign = true;
			
			if (mode == '+')
				op = true;
			else
				op = false;
			continue ;
		}
		lastWasSign = false;
		if (mode != 'i' && mode != 't' && mode != 'k' && mode != 'o' && mode != 'l')
		{
			ErrMode(client, chan->getName(), mode);//472
			return ;
		}
		if (mode == 'k' || mode == 'o' || (mode == 'l' && op))
		{
			if (param_indx >= cmd.params.size() || cmd.params[param_indx].empty())
			{
				ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
				return ;
			}
		}

		if (mode == 'o')
		{
			Client*	target = getClientByNick(cmd.params[param_indx]);

			if (target == NULL)
			{
				ErrCmd(client, 401, cmd.params[param_indx], ERR_NOSUCHNICK);
				return ;
			}
			if (!chan->isMember(target->getFd()))
			{
				ErrClientChannel(client, chan->getName(), cmd.params[param_indx], 441);
				return ;
			}
		}
		else if (mode == 'l' && op)
		{
			std::string	value = cmd.params[param_indx];

			for(size_t j = 0; j < value.size(); j++)
			{
				if (!std::isdigit(static_cast<unsigned char>(value[j])))
				{
					ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
					return ;
				}
			}

			std::stringstream	ss(value);
			size_t			limit = 0;

			if (!(ss >> limit) || !ss.eof() || limit == 0)
			{
				ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
				return ;
			}
		}
		if (mode == 'k' || mode == 'o' || (mode == 'l' && op))
			param_indx++;
		mode_count++;
	}
	if (lastWasSign)
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}

	if (param_indx != cmd.params.size() || mode_count == 0)
	{
		ErrCmd(client, 461, cmd.cmd, ERR_NEEDMOREPARAMS);
		return ;
	}
	
	param_indx = 2;
	op = true;
	
	for (size_t i = 0; i < cmd.params[1].size(); i++)
	{
		char mode = cmd.params[1][i];

		if (mode == '+' || mode == '-')
		{
			if (mode == '+')
				op = true;
			else
				op = false;
			continue ;
		}
		if (mode == 'i')
			chan->setInviteOnly(op);
		else if (mode == 't')
			chan->setTopicRestricted(op);
		else if (mode == 'k')
		{
			if (op)
				chan->setKey(cmd.params[param_indx]);
			else if (!op && chan->getKey() == cmd.params[param_indx])
				chan->setKey("");
			param_indx++;
		}
		else if (mode == 'o')
		{
			Client*	target = getClientByNick(cmd.params[param_indx]);

			if (op)
				chan->addOperator(target->getFd());
			else
				chan->removeOperator(target->getFd());
			param_indx++;
		}
		else if (mode == 'l')
		{
			if (op)
			{
				std::stringstream	ss(cmd.params[param_indx]);
				size_t			limit = 0;

				ss >> limit;
				chan->setLimit(limit);
				param_indx++;
			}
			else
				chan->setLimit(0);
		}
	}
	std::ostringstream	msg;

	msg << clientPrefix(client) << " MODE " << chan->getName() << " ";

	for (std::size_t i = 1; i < cmd.params.size(); i++)
	{
		if (i > 1)
			msg << " ";
		msg << cmd.params[i];
	}
	broadcast( *chan, msg.str(), -1 );
}

parsedCmd	Server::parseCommand(const std::string &line) {

	std::istringstream	input(line);
	std::string		token;
	parsedCmd		command;

	input >> command.cmd;
	
	for (size_t i = 0; i < command.cmd.size(); i++)
		command.cmd[i] = std::toupper(command.cmd[i]);

	while (input >> token)
	{
		if (token[0] == ':')
		{
			std::string	trailing = token.substr(1);
			std::string	tmp;

			std::getline(input, tmp);
				
			command.params.push_back(trailing + tmp);
			break ;
		}
		command.params.push_back(token);
	}
	return (command);
}

void    Server::handleCommand(Client& client, const std::string& line)
{
	parsedCmd	cmd = parseCommand(line);

	if (cmd.cmd.empty())
		return ;
	if (cmd.cmd != "PASS" && cmd.cmd != "NICK" && cmd.cmd != "USER"
			&& cmd.cmd != "QUIT" && cmd.cmd != "PING" && cmd.cmd != "PONG"
			&& cmd.cmd != "CAP" && !client.isRegistered())
	{
		ErrClient(client, 451, ERR_NOTREGISTERED);
		return ;
	}
	
	if (cmd.cmd == "USER")
		handleUser(client, cmd);
	else if (cmd.cmd == "NICK")
		handleNick(client, cmd);
	else if (cmd.cmd == "PASS")
		handlePass(client, cmd);
	else if (cmd.cmd == "PRIVMSG")
		handlePrivmsg(client, cmd);
	else if (cmd.cmd == "JOIN")
		handleJoin(client, cmd);
	else if (cmd.cmd == "PART")
		handlePart(client, cmd);
	else if (cmd.cmd == "TOPIC")
		handleTopic(client, cmd);
	else if (cmd.cmd == "INVITE")
		handleInvite(client, cmd);
	else if (cmd.cmd == "KICK")
		handleKick(client, cmd);
	else if (cmd.cmd == "MODE")
		handleMode(client, cmd);
	else if ( cmd.cmd == "QUIT" )
		handleQuit(client, cmd);
	else if ( cmd.cmd == "PING" )
		handlePing(client, cmd);
	else if ( cmd.cmd == "PONG" )
		return ;
	else if ( cmd.cmd == "CAP" )
		handleCap(client, cmd);
	else	
		ErrCmd(client, 421, cmd.cmd, ERR_UNKNOWNCOMMAND);
}
