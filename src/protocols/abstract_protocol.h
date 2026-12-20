/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#pragma once

#include <string>
#include <vector>

#include "../abstract_ext.h"

class AbstractProtocol
{
public:
	AbstractProtocol(){};
	virtual ~AbstractProtocol() = default;

	virtual bool init(AbstractExt *extension, const std::string &database_id, const std::string &init_str)=0;
	virtual bool callProtocol(std::string input_str, std::string &result, const bool async_method, const unsigned int unique_id=1)=0;
	virtual bool callProtocolArgs(const std::vector<std::string> &args, std::string &result, const bool async_method, const unsigned int unique_id=1)
	{
		std::string joined;
		for (std::size_t i = 0; i < args.size(); ++i)
		{
			if (i > 0) joined += ':';
			joined += args[i];
		}
		return callProtocol(std::move(joined), result, async_method, unique_id);
	}

	AbstractExt *extension_ptr = nullptr;
};
