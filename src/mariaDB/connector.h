/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#pragma once

#include <string>

#include <mariadb/mysql.h>


class MariaDBConnector
{
public:
	MariaDBConnector();
	~MariaDBConnector();

	void init(std::string &host, unsigned int &port, std::string &user, std::string &password, std::string &db,
		bool ssl = false, bool ssl_verify = false,
		const std::string &ssl_ca = "", const std::string &ssl_cert = "", const std::string &ssl_key = "");
	void connect();
	unsigned long long getInsertId();
	int ping();

	MYSQL *mysql_ptr = nullptr;

private:
	bool connected = false;

	struct login_data_struct
	{
		std::string host;
		std::string user;
		std::string password;
		std::string db;
		unsigned int port = 3306;
		bool ssl = false;
		bool ssl_verify = false;
		std::string ssl_ca;
		std::string ssl_cert;
		std::string ssl_key;
	};
	login_data_struct login_data;

	std::string escapeString(std::string &input_str);
};
