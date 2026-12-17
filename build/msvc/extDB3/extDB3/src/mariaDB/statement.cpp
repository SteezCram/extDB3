/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#include "statement.h"

#include <cstring>
#include <sstream>
#include <string>

#include <boost/algorithm/string.hpp>
#include <mariadb/errmsg.h>

#include "exceptions.h"
#include "../md5/md5.h"


namespace
{
	struct StmtResultGuard
	{
		MYSQL_STMT *stmt;
		MYSQL_RES **metadata;
		StmtResultGuard(MYSQL_STMT *s, MYSQL_RES **m) : stmt(s), metadata(m) {}
		~StmtResultGuard()
		{
			if (metadata && *metadata)
			{
				mysql_free_result(*metadata);
				*metadata = nullptr;
			}
			if (stmt)
			{
				mysql_stmt_free_result(stmt);
			}
		}
	};
}


MariaDBStatement::MariaDBStatement()
{
}


MariaDBStatement::~MariaDBStatement(void)
{
	if (mysql_stmt_result_metadata_ptr)
	{
		mysql_free_result(mysql_stmt_result_metadata_ptr);
		mysql_stmt_result_metadata_ptr = nullptr;
	}
	if (mysql_stmt_ptr)
	{
		mysql_stmt_close(mysql_stmt_ptr);
		mysql_stmt_ptr = nullptr;
	}
	bind_data.clear();
	mysql_bind_params.clear();
	param_is_null.clear();
	mysql_bind_result.clear();
}


MariaDBStatement::MariaDBStatement(MariaDBStatement&& other) noexcept
	: prepared(other.prepared),
	  connector_ptr(other.connector_ptr),
	  mysql_stmt_result_metadata_ptr(other.mysql_stmt_result_metadata_ptr),
	  mysql_stmt_ptr(other.mysql_stmt_ptr),
	  mysql_bind_params(std::move(other.mysql_bind_params)),
	  param_is_null(std::move(other.param_is_null)),
	  mysql_bind_result(std::move(other.mysql_bind_result)),
	  fields(other.fields),
	  num_fields(other.num_fields),
	  bind_data(std::move(other.bind_data))
{
	other.prepared = false;
	other.connector_ptr = nullptr;
	other.mysql_stmt_result_metadata_ptr = nullptr;
	other.mysql_stmt_ptr = nullptr;
	other.fields = nullptr;
	other.num_fields = 0;
}


MariaDBStatement& MariaDBStatement::operator=(MariaDBStatement&& other) noexcept
{
	if (this != &other)
	{
		if (mysql_stmt_result_metadata_ptr)
		{
			mysql_free_result(mysql_stmt_result_metadata_ptr);
		}
		if (mysql_stmt_ptr)
		{
			mysql_stmt_close(mysql_stmt_ptr);
		}

		prepared = other.prepared;
		connector_ptr = other.connector_ptr;
		mysql_stmt_result_metadata_ptr = other.mysql_stmt_result_metadata_ptr;
		mysql_stmt_ptr = other.mysql_stmt_ptr;
		mysql_bind_params = std::move(other.mysql_bind_params);
		param_is_null = std::move(other.param_is_null);
		mysql_bind_result = std::move(other.mysql_bind_result);
		fields = other.fields;
		num_fields = other.num_fields;
		bind_data = std::move(other.bind_data);

		other.prepared = false;
		other.connector_ptr = nullptr;
		other.mysql_stmt_result_metadata_ptr = nullptr;
		other.mysql_stmt_ptr = nullptr;
		other.fields = nullptr;
		other.num_fields = 0;
	}
	return *this;
}


void MariaDBStatement::init(MariaDBConnector &connector)
{
	connector_ptr = &connector;
}


void MariaDBStatement::create()
{
	if (mysql_stmt_ptr)
	{
		mysql_stmt_close(mysql_stmt_ptr);
		mysql_stmt_ptr = nullptr;
		prepared = false;
	}
	mysql_stmt_ptr = mysql_stmt_init(connector_ptr->mysql_ptr);
	if (!mysql_stmt_ptr)
	{
		throw MariaDBStatementException0(connector_ptr->mysql_ptr);
	}
}


void MariaDBStatement::prepare(std::string &sql_query)
{
	if (!prepared)
	{
		unsigned long len = static_cast<unsigned long>(sql_query.length());
		int return_code = mysql_stmt_prepare(mysql_stmt_ptr, sql_query.c_str(), len);
		if (return_code != 0)
		{
			int error_code = mysql_errno(connector_ptr->mysql_ptr);
			if ((error_code == CR_SERVER_GONE_ERROR) || (error_code == CR_SERVER_LOST))
			{
				return_code = mysql_stmt_prepare(mysql_stmt_ptr, sql_query.c_str(), len);
			}
			if (return_code != 0) throw MariaDBStatementException0(connector_ptr->mysql_ptr);
		}
		prepared = true;
	}
}


unsigned long MariaDBStatement::getParamsCount()
{
	return mysql_stmt_param_count(mysql_stmt_ptr);
}


void MariaDBStatement::bindParams(std::vector<MariaDBStatement::mysql_bind_param> &params)
{
	unsigned long params_count = mysql_stmt_param_count(mysql_stmt_ptr);

	if (params.size() != static_cast<std::size_t>(params_count))
	{
		throw extDB3Exception("SQL Invalid Number of Inputs Got " + std::to_string(params.size()) + " Expected " + std::to_string(params_count));
	}

	mysql_bind_params.clear();
	param_is_null.clear();
	if (params_count == 0)
	{
		return;
	}

	mysql_bind_params.resize(params_count);
	param_is_null.assign(params_count, 0);

	for (unsigned long idx = 0; idx < params_count; ++idx)
	{
		MYSQL_BIND mysql_bind = {};
		MariaDBStatement::mysql_bind_param &param = params[idx];

		switch (param.type)
		{
			case MYSQL_TYPE_DATE:
			case MYSQL_TYPE_TIME:
			case MYSQL_TYPE_DATETIME:
			{
				std::memset(&param.time_buffer, 0, sizeof(MYSQL_TIME));
				if (param.type == MYSQL_TYPE_DATE)
				{
					param.time_buffer.time_type = MYSQL_TIMESTAMP_DATE;
				}
				else if (param.type == MYSQL_TYPE_TIME)
				{
					param.time_buffer.time_type = MYSQL_TIMESTAMP_TIME;
				}
				else
				{
					param.time_buffer.time_type = MYSQL_TIMESTAMP_DATETIME;
				}

				if (param.buffer.size() > 2)
				{
					param.buffer.erase(0, 1);
					param.buffer.pop_back();

					std::vector<std::string> tokens;
					boost::split(tokens, param.buffer, boost::is_any_of(","));
					for (std::size_t t = 0; t < tokens.size(); ++t)
					{
						try
						{
							unsigned int time_value = static_cast<unsigned int>(std::stoul(tokens[t]));
							switch (t)
							{
								case 0:
									param.time_buffer.year = time_value;
									break;
								case 1:
									param.time_buffer.month = time_value;
									break;
								case 2:
									param.time_buffer.day = time_value;
									break;
								case 3:
									param.time_buffer.hour = time_value;
									break;
								case 4:
									param.time_buffer.minute = time_value;
									break;
								case 5:
									param.time_buffer.second = time_value;
									break;
								default:
									throw extDB3Exception("Invalid Time Format: [" + param.buffer + "]");
							}
						}
						catch (const extDB3Exception&)
						{
							throw;
						}
						catch (std::exception const &)
						{
							throw extDB3Exception("Invalid Time Format: [" + param.buffer + "]");
						}
					}
				}
				else
				{
					throw extDB3Exception("Invalid Time Format: " + param.buffer);
				}
				mysql_bind.buffer_type = param.type;
				mysql_bind.buffer = &param.time_buffer;
				mysql_bind.buffer_length = sizeof(MYSQL_TIME);
				break;
			}

			case MYSQL_TYPE_TINY:
			case MYSQL_TYPE_SHORT:
			case MYSQL_TYPE_INT24:
			case MYSQL_TYPE_LONG:
			case MYSQL_TYPE_FLOAT:
			case MYSQL_TYPE_DOUBLE:
			case MYSQL_TYPE_LONGLONG:
			case MYSQL_TYPE_DECIMAL:
			case MYSQL_TYPE_NEWDECIMAL:
			case MYSQL_TYPE_STRING:
			case MYSQL_TYPE_VARCHAR:
			case MYSQL_TYPE_VAR_STRING:
			case MYSQL_TYPE_TINY_BLOB:
			case MYSQL_TYPE_MEDIUM_BLOB:
			case MYSQL_TYPE_LONG_BLOB:
			case MYSQL_TYPE_BLOB:
			{
				mysql_bind.buffer_type = MYSQL_TYPE_STRING;
				param.buffer_c.reset(new char[param.length + 1]);
				if (param.length > 0)
				{
					std::memcpy(param.buffer_c.get(), param.buffer.data(), param.length);
				}
				param.buffer_c[param.length] = '\0';
				mysql_bind.buffer = param.buffer_c.get();
				mysql_bind.buffer_length = static_cast<unsigned long>(param.length);
				break;
			}
			case MYSQL_TYPE_NULL:
			{
				param_is_null[idx] = 1;
				mysql_bind.buffer_type = MYSQL_TYPE_NULL;
				mysql_bind.buffer = nullptr;
				mysql_bind.buffer_length = 0;
				mysql_bind.is_null = &param_is_null[idx];
				break;
			}
			default:
				throw extDB3Exception("Unknown Field Type: " + std::to_string(param.type));
		}
		mysql_bind_params[idx] = mysql_bind;
	}

	if (mysql_stmt_bind_param(mysql_stmt_ptr, mysql_bind_params.data()) != 0)
	{
		throw MariaDBStatementException1(mysql_stmt_ptr);
	}
}


bool MariaDBStatement::errorCheck()
{
	return (mysql_stmt_ptr != nullptr) && (mysql_stmt_errno(mysql_stmt_ptr) != 0);
}


void MariaDBStatement::execute(const std::vector<sql_option> &output_options, const std::string &strip_chars, int strip_chars_mode, std::string &insertID, std::vector<std::vector<std::string>> &results)
{
	results.clear();
	static const sql_option default_option{};

	// Request exact max_length metadata so NULL, TEXT, JSON, and LONGTEXT buffers match actual fetched data
	my_bool update_max_len = 1;
	mysql_stmt_attr_set(mysql_stmt_ptr, STMT_ATTR_UPDATE_MAX_LENGTH, &update_max_len);

	if (mysql_stmt_execute(mysql_stmt_ptr) != 0)
	{
		throw MariaDBStatementException1(mysql_stmt_ptr);
	}

	if (mysql_stmt_store_result(mysql_stmt_ptr) != 0)
	{
		throw MariaDBStatementException1(mysql_stmt_ptr);
	}

	StmtResultGuard guard(mysql_stmt_ptr, &mysql_stmt_result_metadata_ptr);
	insertID = std::to_string(mysql_stmt_insert_id(mysql_stmt_ptr));

	mysql_stmt_result_metadata_ptr = mysql_stmt_result_metadata(mysql_stmt_ptr);
	if (!mysql_stmt_result_metadata_ptr)
	{
		return;
	}

	num_fields = mysql_num_fields(mysql_stmt_result_metadata_ptr);
	fields = mysql_fetch_fields(mysql_stmt_result_metadata_ptr);
	if (num_fields == 0 || !fields)
	{
		return;
	}

	mysql_bind_result.assign(num_fields, MYSQL_BIND{});
	bind_data.clear();
	bind_data.resize(num_fields);

	for (unsigned int i = 0; i < num_fields; i++)
	{
		switch (fields[i].type)
		{
			case MYSQL_TYPE_NULL:
			{
				mysql_bind_result[i].buffer_type = MYSQL_TYPE_NULL;
				mysql_bind_result[i].buffer = nullptr;
				mysql_bind_result[i].buffer_length = 0;
				break;
			}
			case MYSQL_TYPE_DATE:
			case MYSQL_TYPE_TIME:
			case MYSQL_TYPE_TIMESTAMP:
			case MYSQL_TYPE_DATETIME:
			{
				mysql_bind_result[i].buffer_type = fields[i].type;
				mysql_bind_result[i].buffer = &bind_data[i].buffer_mysql_time;
				mysql_bind_result[i].buffer_length = sizeof(MYSQL_TIME);
				break;
			}
			case MYSQL_TYPE_TINY:
			{
				mysql_bind_result[i].buffer_type = MYSQL_TYPE_TINY;
				mysql_bind_result[i].buffer = &bind_data[i].buffer_tiny;
				mysql_bind_result[i].buffer_length = sizeof(bind_data[i].buffer_tiny);
				break;
			}
			case MYSQL_TYPE_SHORT:
			{
				mysql_bind_result[i].buffer_type = MYSQL_TYPE_SHORT;
				mysql_bind_result[i].buffer = &bind_data[i].buffer_short;
				mysql_bind_result[i].buffer_length = sizeof(bind_data[i].buffer_short);
				break;
			}
			case MYSQL_TYPE_INT24:
			case MYSQL_TYPE_LONG:
			{
				mysql_bind_result[i].buffer_type = MYSQL_TYPE_LONG;
				mysql_bind_result[i].buffer = &bind_data[i].buffer_long;
				mysql_bind_result[i].buffer_length = sizeof(bind_data[i].buffer_long);
				break;
			}
			case MYSQL_TYPE_LONGLONG:
			{
				mysql_bind_result[i].buffer_type = MYSQL_TYPE_LONGLONG;
				mysql_bind_result[i].buffer = &bind_data[i].buffer_longlong;
				mysql_bind_result[i].buffer_length = sizeof(bind_data[i].buffer_longlong);
				break;
			}
			case MYSQL_TYPE_FLOAT:
			{
				mysql_bind_result[i].buffer_type = MYSQL_TYPE_FLOAT;
				mysql_bind_result[i].buffer = &bind_data[i].buffer_float;
				mysql_bind_result[i].buffer_length = sizeof(bind_data[i].buffer_float);
				break;
			}
			case MYSQL_TYPE_DOUBLE:
			{
				mysql_bind_result[i].buffer_type = MYSQL_TYPE_DOUBLE;
				mysql_bind_result[i].buffer = &bind_data[i].buffer_double;
				mysql_bind_result[i].buffer_length = sizeof(bind_data[i].buffer_double);
				break;
			}
			default:
			{
				// Always keep at least a 1-byte buffer so MariaDB Connector/C never sees a NULL buffer for MYSQL_TYPE_STRING
				unsigned long len = fields[i].max_length;
				bind_data[i].buffer.resize(static_cast<std::size_t>(len) + 1);
				mysql_bind_result[i].buffer_type = MYSQL_TYPE_STRING;
				mysql_bind_result[i].buffer = bind_data[i].buffer.data();
				mysql_bind_result[i].buffer_length = len;
				break;
			}
		}

		mysql_bind_result[i].length = &(bind_data[i].length);
		mysql_bind_result[i].is_null = &(bind_data[i].isNull);
		mysql_bind_result[i].is_unsigned = (fields[i].flags & UNSIGNED_FLAG) ? 1 : 0;
		mysql_bind_result[i].error = &(bind_data[i].error);
	}

	if (mysql_stmt_bind_result(mysql_stmt_ptr, mysql_bind_result.data()) != 0)
	{
		throw MariaDBStatementException1(mysql_stmt_ptr);
	}

	while (true)
	{
		int fetch_rc = mysql_stmt_fetch(mysql_stmt_ptr);
		if (fetch_rc == MYSQL_NO_DATA)
		{
			break;
		}
		if (fetch_rc == MYSQL_DATA_TRUNCATED)
		{
			for (unsigned int i = 0; i < num_fields; i++)
			{
				if (bind_data[i].error && !bind_data[i].isNull && mysql_bind_result[i].buffer_type == MYSQL_TYPE_STRING)
				{
					unsigned long required_len = bind_data[i].length;
					bind_data[i].buffer.resize(static_cast<std::size_t>(required_len) + 1);
					MYSQL_BIND refetch_bind = mysql_bind_result[i];
					refetch_bind.buffer = bind_data[i].buffer.data();
					refetch_bind.buffer_length = required_len;
					if (mysql_stmt_fetch_column(mysql_stmt_ptr, &refetch_bind, i, 0) != 0)
					{
						throw MariaDBStatementException1(mysql_stmt_ptr);
					}
				}
			}
		}
		else if (fetch_rc != 0)
		{
			throw MariaDBStatementException1(mysql_stmt_ptr);
		}

		std::vector<std::string> result;
		result.reserve(num_fields);
		for (unsigned int i = 0; i < num_fields; i++)
		{
			const sql_option &opt = (i < output_options.size()) ? output_options[i] : default_option;
			if (bind_data[i].isNull || fields[i].type == MYSQL_TYPE_NULL)
			{
				if (opt.nullConvert)
				{
					result.emplace_back("objNull");
				}
				else
				{
					result.emplace_back("\"\"");
				}
				continue;
			}

			switch (fields[i].type)
			{
				case MYSQL_TYPE_DATE:
				case MYSQL_TYPE_TIME:
				case MYSQL_TYPE_DATETIME:
				case MYSQL_TYPE_TIMESTAMP:
				{
					result.emplace_back("[" +
						std::to_string(bind_data[i].buffer_mysql_time.year) + "," +
						std::to_string(bind_data[i].buffer_mysql_time.month) + "," +
						std::to_string(bind_data[i].buffer_mysql_time.day) + "," +
						std::to_string(bind_data[i].buffer_mysql_time.hour) + "," +
						std::to_string(bind_data[i].buffer_mysql_time.minute) + "," +
						std::to_string(bind_data[i].buffer_mysql_time.second) +
					"]");
					break;
				}
				default:
				{
					std::string tmp_str;
					const bool is_unsigned = (fields[i].flags & UNSIGNED_FLAG) != 0;

					switch (fields[i].type)
					{
						case MYSQL_TYPE_TINY:
							if (is_unsigned)
							{
								tmp_str = std::to_string(static_cast<unsigned int>(static_cast<uint8_t>(bind_data[i].buffer_tiny)));
							}
							else
							{
								tmp_str = std::to_string(static_cast<int>(bind_data[i].buffer_tiny));
							}
							break;
						case MYSQL_TYPE_SHORT:
							if (is_unsigned)
							{
								tmp_str = std::to_string(static_cast<uint16_t>(bind_data[i].buffer_short));
							}
							else
							{
								tmp_str = std::to_string(bind_data[i].buffer_short);
							}
							break;
						case MYSQL_TYPE_DOUBLE:
							tmp_str = std::to_string(bind_data[i].buffer_double);
							break;
						case MYSQL_TYPE_FLOAT:
							tmp_str = std::to_string(bind_data[i].buffer_float);
							break;
						case MYSQL_TYPE_INT24:
						case MYSQL_TYPE_LONG:
							if (is_unsigned)
							{
								tmp_str = std::to_string(static_cast<uint32_t>(bind_data[i].buffer_long));
							}
							else
							{
								tmp_str = std::to_string(bind_data[i].buffer_long);
							}
							break;
						case MYSQL_TYPE_LONGLONG:
							if (is_unsigned)
							{
								tmp_str = std::to_string(static_cast<uint64_t>(bind_data[i].buffer_longlong));
							}
							else
							{
								tmp_str = std::to_string(bind_data[i].buffer_longlong);
							}
							break;
						default:
						{
							std::size_t copy_len = std::min(static_cast<std::size_t>(bind_data[i].length), bind_data[i].buffer.size());
							tmp_str.assign(bind_data[i].buffer.data(), copy_len);
							break;
						}
					}

					if (opt.strip)
					{
						std::string stripped_str(tmp_str);
						for (auto &strip_char : strip_chars)
						{
							boost::erase_all(stripped_str, std::string(1, strip_char));
						}
						if (stripped_str != tmp_str)
						{
							switch (strip_chars_mode)
							{
								case 2:
									throw extDB3Exception("Bad Character detected from database query");
							}
							tmp_str = std::move(stripped_str);
						}
					}
					if (opt.beguidConvert)
					{
						try
						{
							uint64_t steamID = std::stoull(tmp_str, nullptr);
							std::stringstream bestring;
							int idx = 0;
							uint8_t parts[8] = { 0 };
							do parts[idx++] = static_cast<uint8_t>(steamID & 0xFF);
							while ((steamID >>= 8) && idx < 8);
							bestring << "BE";
							for (std::size_t j = 0; j < sizeof(parts); j++)
							{
								bestring << static_cast<char>(parts[j]);
							}
							tmp_str = md5(bestring.str());
						}
						catch (std::exception const &)
						{
							tmp_str = "ERROR";
						}
					}
					if (opt.boolConvert)
					{
						if (tmp_str == "1")
						{
							tmp_str = "true";
						}
						else
						{
							tmp_str = "false";
						}
					}
					if (opt.string_remove_escape_quotes)
					{
						boost::replace_all(tmp_str, "\"\"", "\"");
					}
					if (opt.string_add_escape_quotes)
					{
						boost::replace_all(tmp_str, "\"", "\"\"");
					}
					if (opt.stringify)
					{
						tmp_str = "\"" + tmp_str + "\"";
					}
					if (opt.stringify2)
					{
						tmp_str = "'" + tmp_str + "'";
					}
					result.push_back(std::move(tmp_str));
				}
			}
		}
		results.push_back(std::move(result));
	}

	mysql_bind_result.clear();
	bind_data.clear();
}
