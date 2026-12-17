/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <mariadb/mysql.h>

#include "abstract.h"
#include "binder.h"
#include "connector.h"


class MariaDBStatement
{
public:
	MariaDBStatement();
	~MariaDBStatement();
	MariaDBStatement(const MariaDBStatement&) = delete;
	MariaDBStatement& operator=(const MariaDBStatement&) = delete;
	MariaDBStatement(MariaDBStatement&& other) noexcept;
	MariaDBStatement& operator=(MariaDBStatement&& other) noexcept;

	struct mysql_bind_param
	{
		enum_field_types type = MYSQL_TYPE_NULL;
		std::string buffer;
		std::unique_ptr<char[]> buffer_c;
		std::size_t length = 0;
		bool is_unsigned = false;
		MYSQL_TIME time_buffer = {};
	};

	void init(MariaDBConnector &connector);
	void create();
	void prepare(std::string & sql_query);
	unsigned long getParamsCount();
	void bindParams(std::vector<mysql_bind_param> &params);
	void execute(const std::vector<sql_option> &output_options, const std::string &strip_chars, int strip_chars_mode, std::string &insertID, std::vector<std::vector<std::string>> &result_vec);
	bool errorCheck();

private:
	bool prepared = false;
	MariaDBConnector *connector_ptr = nullptr;

	MYSQL_RES *mysql_stmt_result_metadata_ptr = nullptr;
	MYSQL_STMT *mysql_stmt_ptr = nullptr;

	std::vector<MYSQL_BIND> mysql_bind_params;
	std::vector<my_bool> param_is_null;
	std::vector<MYSQL_BIND> mysql_bind_result;
	MYSQL_FIELD *fields = nullptr;

	unsigned int num_fields = 0;

	struct mysql_bind_field
	{
		unsigned long      length = 0;
		my_bool            isNull = 0;
		my_bool            error = 0;

		std::vector<char>  buffer;
		int8_t             buffer_tiny = 0;
		int16_t            buffer_short = 0;
		int32_t            buffer_long = 0;
		int64_t            buffer_longlong = 0;
		float              buffer_float = 0.0f;
		double             buffer_double = 0.0;

		MYSQL_TIME         buffer_mysql_time = {};
	};
	std::vector<mysql_bind_field> bind_data;
};
