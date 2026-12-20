/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#pragma once

#include <iostream>
#include <exception>
#include <string>

#include <mariadb/mysql.h>


class extDB3Exception : public std::exception
{
public:
	extDB3Exception(std::string msg) : msg(std::move(msg)) {}
	virtual const char* what() const noexcept override
	{
		return msg.c_str();
	}
private:
	std::string msg;
};


class MariaDBConnectorException: public std::exception
{
public:
	MariaDBConnectorException(MYSQL *mysql_ptr)
		: msg(mysql_ptr ? mysql_error(mysql_ptr) : "Unknown MariaDB connector error") {}
	MariaDBConnectorException(std::string error_msg)
		: msg(std::move(error_msg)) {}
	virtual const char* what() const noexcept override
	{
		return msg.c_str();
	}
private:
	std::string msg;
};


class MariaDBStatementException0: public std::exception
{
public:
	MariaDBStatementException0(MYSQL *mysql_ptr)
		: msg(mysql_ptr ? mysql_error(mysql_ptr) : "Unknown MariaDB statement error") {}
	virtual const char* what() const noexcept override
	{
		#ifdef DEBUG_TESTING
			std::cout << "ERROR" << std::endl;
			std::cout << msg << std::endl;
		#endif
		return msg.c_str();
	}
private:
	std::string msg;
};


class MariaDBStatementException1: public std::exception
{
public:
	MariaDBStatementException1(MYSQL_STMT *mysql_stmt_ptr)
		: msg(mysql_stmt_ptr ? mysql_stmt_error(mysql_stmt_ptr) : "Unknown MariaDB statement error") {}
	virtual const char* what() const noexcept override
	{
		#ifdef DEBUG_TESTING
			std::cout << "ERROR" << std::endl;
			std::cout << msg << std::endl;
		#endif
		return msg.c_str();
	}
private:
	std::string msg;
};


class MariaDBQueryException: public std::exception
{
public:
	MariaDBQueryException(MYSQL *mysql_ptr)
		: msg(mysql_ptr ? mysql_error(mysql_ptr) : "Unknown MariaDB query error") {}
	virtual const char* what() const noexcept override
	{
		return msg.c_str();
	}
private:
	std::string msg;
};
