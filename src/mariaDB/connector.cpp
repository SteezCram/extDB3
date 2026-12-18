/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#include "connector.h"

#include <iostream>

#include "exceptions.h"


MariaDBConnector::MariaDBConnector()
{
}


MariaDBConnector::~MariaDBConnector(void)
{
	if (mysql_ptr)
	{
		mysql_close(mysql_ptr);
		mysql_ptr = nullptr;
	}
	connected = false;
}


void MariaDBConnector::init(std::string &host, unsigned int &port, std::string &user, std::string &password, std::string &db,
	bool ssl, bool ssl_verify, const std::string &ssl_ca, const std::string &ssl_cert, const std::string &ssl_key)
{
	login_data.host = host;
	login_data.port = port;
	login_data.user = user;
	login_data.password = password;
	login_data.db = db;
	login_data.ssl = ssl;
	login_data.ssl_verify = ssl_verify;
	login_data.ssl_ca = ssl_ca;
	login_data.ssl_cert = ssl_cert;
	login_data.ssl_key = ssl_key;
}


void MariaDBConnector::connect()
{
	if (mysql_ptr)
	{
		mysql_close(mysql_ptr);
		mysql_ptr = nullptr;
	}
	connected = false;

	mysql_ptr = mysql_init(nullptr);
	if (!mysql_ptr)
	{
		throw MariaDBConnectorException("mysql_init failed: out of memory");
	}

	my_bool reconnect = 1;
	mysql_optionsv(mysql_ptr, MYSQL_OPT_RECONNECT, &reconnect);
	mysql_optionsv(mysql_ptr, MYSQL_SET_CHARSET_NAME, (void *)"utf8mb4");

	// MariaDB Connector/C 3.4+ enables peer cert verification (forcing TLS) by default.
	// Explicitly honor the profile's SSL settings so non-TLS servers work out of the box.
	my_bool ssl_verify = login_data.ssl_verify ? 1 : 0;
	my_bool ssl_enforce = login_data.ssl ? 1 : 0;
	mysql_optionsv(mysql_ptr, MYSQL_OPT_SSL_VERIFY_SERVER_CERT, &ssl_verify);
	mysql_optionsv(mysql_ptr, MYSQL_OPT_SSL_ENFORCE, &ssl_enforce);
	if (!login_data.ssl_ca.empty())
	{
		mysql_optionsv(mysql_ptr, MYSQL_OPT_SSL_CA, (void *)login_data.ssl_ca.c_str());
	}
	if (!login_data.ssl_cert.empty())
	{
		mysql_optionsv(mysql_ptr, MYSQL_OPT_SSL_CERT, (void *)login_data.ssl_cert.c_str());
	}
	if (!login_data.ssl_key.empty())
	{
		mysql_optionsv(mysql_ptr, MYSQL_OPT_SSL_KEY, (void *)login_data.ssl_key.c_str());
	}

	if (!(mysql_real_connect(mysql_ptr, login_data.host.c_str(), login_data.user.c_str(), login_data.password.c_str(), login_data.db.c_str(), login_data.port, 0, 0)))
	{
		MariaDBConnectorException err(mysql_ptr);
		mysql_close(mysql_ptr);
		mysql_ptr = nullptr;
		throw err;
	}
	connected = true;
}


unsigned long long MariaDBConnector::getInsertId()
{
	return (mysql_insert_id(mysql_ptr));
}

int MariaDBConnector::ping()
{
	return (mysql_ping(mysql_ptr));
}


std::string MariaDBConnector::escapeString(std::string &input_str)
{
	std::string output_str((input_str.size() * 2) + 1, '\0');
	unsigned long len = mysql_real_escape_string(mysql_ptr, &output_str[0], input_str.c_str(), static_cast<unsigned long>(input_str.size()));
	output_str.resize(len);
	return output_str;
}
