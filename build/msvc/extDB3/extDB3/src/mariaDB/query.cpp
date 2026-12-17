/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#include "query.h"

#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>

#include <boost/algorithm/string.hpp>
#include <mariadb/errmsg.h>

#include "exceptions.h"
#include "../md5/md5.h"

namespace
{
	struct MysqlResultGuard
	{
		MYSQL_RES *res;
		explicit MysqlResultGuard(MYSQL_RES *r) : res(r) {}
		~MysqlResultGuard()
		{
			if (res)
			{
				mysql_free_result(res);
			}
		}
	};
}


MariaDBQuery::MariaDBQuery()
{
	loc_date = std::locale(std::locale::classic(), new boost::posix_time::time_input_facet("%Y-%m-%d"));
	loc_datetime = std::locale(std::locale::classic(), new boost::posix_time::time_input_facet("%Y-%m-%d %H:%M:%S"));
	loc_time = std::locale(std::locale::classic(), new boost::posix_time::time_input_facet("%H:%M:%S"));
}


MariaDBQuery::~MariaDBQuery(void)
{
}


void MariaDBQuery::init(MariaDBConnector &connector)
{
	connector_ptr = &connector;
}


void MariaDBQuery::get(const std::vector<sql_option> &output_options, const std::string &strip_chars, int strip_chars_mode, std::string &insertID, std::vector<std::vector<std::string>> &result_vec)
{
	result_vec.clear();
	static const sql_option default_option{};
	do {
		MYSQL_RES *result = (mysql_store_result(connector_ptr->mysql_ptr));
		insertID = std::to_string(mysql_insert_id(connector_ptr->mysql_ptr));
		if (!result)
		{
			std::string error_msg(mysql_error(connector_ptr->mysql_ptr));
			if (!error_msg.empty())
			{
				throw MariaDBQueryException(connector_ptr->mysql_ptr);
			}
		} else {
			MysqlResultGuard guard(result);
			unsigned int num_fields = mysql_num_fields(result);
			if (num_fields > 0)
			{
				MYSQL_ROW row;
				MYSQL_FIELD *fields = mysql_fetch_fields(result);

				while ((row = mysql_fetch_row(result)) != NULL)
				{
					unsigned long *lengths = mysql_fetch_lengths(result);
					std::vector<std::string> field_row;
					field_row.reserve(num_fields);
					for (unsigned int i = 0; i < num_fields; i++)
					{
						const sql_option &opt = (i < output_options.size()) ? output_options[i] : default_option;
						if (!row[i])
						{
							if (opt.nullConvert)
							{
								field_row.emplace_back("objNull");
							} else {
								field_row.emplace_back("\"\"");
							}
							continue;
						}

						switch (fields[i].type)
						{
							case MYSQL_TYPE_DATE:
							{
								try
								{
									std::istringstream is(row[i]);
									is.imbue(loc_date);
									boost::posix_time::ptime ptime;
									is >> ptime;

									std::stringstream stream;
									facet = new boost::posix_time::time_facet();
									facet->format("[%Y,%m,%d]");
									stream.imbue(std::locale(std::locale::classic(), facet));
									stream << ptime;
									std::string tmp_str = stream.str();
									if (tmp_str != "not-a-date-time")
									{
										field_row.push_back(std::move(tmp_str));
									} else {
										field_row.emplace_back("[]");
									}
								}
								catch(std::exception& e)
								{
									field_row.emplace_back("[]");
								}
								break;
							}
							case MYSQL_TYPE_TIMESTAMP:
							case MYSQL_TYPE_DATETIME:
							{
								try
								{
									std::istringstream is(row[i]);
									is.imbue(loc_datetime);
									boost::posix_time::ptime ptime;
									is >> ptime;

									std::stringstream stream;
									facet = new boost::posix_time::time_facet();
									facet->format("[%Y,%m,%d,%H,%M,%S]");
									stream.imbue(std::locale(std::locale::classic(), facet));
									stream << ptime;
									std::string tmp_str = stream.str();
									if (tmp_str != "not-a-date-time")
									{
										field_row.push_back(std::move(tmp_str));
									} else {
										field_row.emplace_back("[]");
									}
								}
								catch(std::exception& e)
								{
									field_row.emplace_back("[]");
								}
								break;
							}
							case MYSQL_TYPE_TIME:
							{
								try
								{
									std::istringstream is(row[i]);
									is.imbue(loc_time);
									boost::posix_time::ptime ptime;
									is >> ptime;

									std::stringstream stream;
									facet = new boost::posix_time::time_facet();
									facet->format("[%H,%M,%S]");
									stream.imbue(std::locale(std::locale::classic(), facet));
									stream << ptime;
									std::string tmp_str = stream.str();
									if (tmp_str != "not-a-date-time")
									{
										field_row.push_back(std::move(tmp_str));
									} else {
										field_row.emplace_back("[]");
									}
								}
								catch(std::exception& e)
								{
									field_row.emplace_back("[]");
								}
								break;
							}
							case MYSQL_TYPE_NULL:
							{
								if (opt.nullConvert)
								{
									field_row.emplace_back("objNull");
								} else {
									field_row.emplace_back("\"\"");
								}
								break;
							}
							default:
							{
								std::string tmp_str(row[i], lengths ? lengths[i] : std::strlen(row[i]));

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
										for (std::size_t j = 0; j < sizeof(parts); j++) {
											bestring << static_cast<char>(parts[j]);
										}
										tmp_str = md5(bestring.str());
									}
									catch(std::exception const & e)
									{
										tmp_str = "ERROR";
									}
								}
								if (opt.boolConvert)
								{
									if (tmp_str == "1")
									{
										tmp_str = "true";
									} else {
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
								field_row.push_back(std::move(tmp_str));
							}
						}
					}
					result_vec.push_back(std::move(field_row));
				}
			}
		}
	} while ((mysql_next_result(connector_ptr->mysql_ptr)) == 0);
}


void MariaDBQuery::get(int &check_dataType_string, bool &check_dataType_null, std::string &insertID, std::vector<std::vector<std::string>> &result_vec)
{
	result_vec.clear();
	do {
		MYSQL_RES *result = (mysql_store_result(connector_ptr->mysql_ptr));
		insertID = std::to_string(mysql_insert_id(connector_ptr->mysql_ptr));
		if (!result)
		{
			std::string error_msg(mysql_error(connector_ptr->mysql_ptr));
			if (!error_msg.empty())
			{
				throw MariaDBQueryException(connector_ptr->mysql_ptr);
			}
		} else {
			MysqlResultGuard guard(result);
			unsigned int num_fields = mysql_num_fields(result);
			if (num_fields > 0)
			{
				MYSQL_ROW row;
				MYSQL_FIELD *fields = mysql_fetch_fields(result);
				while ((row = mysql_fetch_row(result)) != NULL)
				{
					unsigned long *lengths = mysql_fetch_lengths(result);
					std::vector<std::string> field_row;
					field_row.reserve(num_fields);
					for (unsigned int i = 0; i < num_fields; i++)
					{
						if (!(row[i]))
						{
							if (check_dataType_null)
							{
								field_row.emplace_back("objNull");
							} else {
								field_row.emplace_back("\"\"");
							}
						} else {
							switch(fields[i].type)
							{
								case MYSQL_TYPE_STRING:
								case MYSQL_TYPE_VAR_STRING:
								{
									std::string tmp_str(row[i], lengths ? lengths[i] : std::strlen(row[i]));
									if (tmp_str.empty())
									{
										if (check_dataType_null)
										{
											field_row.emplace_back("objNull");
										} else {
											field_row.emplace_back("\"\"");
										}
									} else {
										switch (check_dataType_string)
										{
											case 1:
												field_row.emplace_back(('"' + std::move(tmp_str) + '"'));
												break;
											case 2:
												field_row.emplace_back(('\'' + std::move(tmp_str) + '\''));
												break;
											default:
												field_row.push_back(std::move(tmp_str));
										}
									}
									break;
								};
								case MYSQL_TYPE_TINY_BLOB:
								case MYSQL_TYPE_MEDIUM_BLOB:
								case MYSQL_TYPE_LONG_BLOB:
								case MYSQL_TYPE_BLOB:
								{
									std::string tmp_str(row[i], lengths ? lengths[i] : std::strlen(row[i]));
									if (tmp_str.empty())
									{
										if (check_dataType_null)
										{
											field_row.emplace_back("objNull");
										} else {
											field_row.emplace_back("\"\"");
										}
									} else {
										field_row.push_back(std::move(tmp_str));
									}
									break;
								}
								case MYSQL_TYPE_DATE:
								{
									try
									{
										std::istringstream is(row[i]);
										is.imbue(loc_date);
										boost::posix_time::ptime ptime;
										is >> ptime;

										std::stringstream stream;
										facet = new boost::posix_time::time_facet();
										facet->format("[%Y,%m,%d]");
										stream.imbue(std::locale(std::locale::classic(), facet));
										stream << ptime;
										std::string tmp_str = stream.str();
										if (tmp_str != "not-a-date-time")
										{
											field_row.push_back(std::move(tmp_str));
										} else {
											field_row.emplace_back("[]");
										}
									}
									catch(std::exception& e)
									{
										field_row.emplace_back("[]");
									}
									break;
								}
								case MYSQL_TYPE_TIMESTAMP:
								case MYSQL_TYPE_DATETIME:
								{
									try
									{
										std::istringstream is(row[i]);
										is.imbue(loc_datetime);
										boost::posix_time::ptime ptime;
										is >> ptime;

										std::stringstream stream;
										facet = new boost::posix_time::time_facet();
										facet->format("[%Y,%m,%d,%H,%M,%S]");
										stream.imbue(std::locale(std::locale::classic(), facet));
										stream << ptime;
										std::string tmp_str = stream.str();
										if (tmp_str != "not-a-date-time")
										{
											field_row.push_back(std::move(tmp_str));
										} else {
											field_row.emplace_back("[]");
										}
									}
									catch(std::exception& e)
									{
										field_row.emplace_back("[]");
									}
									break;
								}
								case MYSQL_TYPE_TIME:
								{
									try
									{
										std::istringstream is(row[i]);
										is.imbue(loc_time);
										boost::posix_time::ptime ptime;
										is >> ptime;

										std::stringstream stream;
										facet = new boost::posix_time::time_facet();
										facet->format("[%H,%M,%S]");
										stream.imbue(std::locale(std::locale::classic(), facet));
										stream << ptime;
										std::string tmp_str = stream.str();
										if (tmp_str != "not-a-date-time")
										{
											field_row.push_back(std::move(tmp_str));
										} else {
											field_row.emplace_back("[]");
										}
									}
									catch(std::exception& e)
									{
										field_row.emplace_back("[]");
									}
									break;
								}
								case MYSQL_TYPE_NULL:
								{
									if (check_dataType_null)
									{
										field_row.emplace_back("objNull");
									} else {
										field_row.emplace_back("\"\"");
									}
									break;
								}
								default:
								{
									field_row.emplace_back(row[i], lengths ? lengths[i] : std::strlen(row[i]));
								}
							}
						}
					}
					result_vec.push_back(std::move(field_row));
				}
			}
		}
	} while ((mysql_next_result(connector_ptr->mysql_ptr)) == 0);
}


void MariaDBQuery::send(std::string &sql_query)
{
	unsigned long len = sql_query.length();
	int return_code = mysql_real_query(connector_ptr->mysql_ptr, sql_query.c_str(), len);
	if (return_code != 0)
	{
		int error_code = mysql_errno(connector_ptr->mysql_ptr);
		if ((error_code == CR_SERVER_GONE_ERROR) || (error_code == CR_SERVER_LOST))
		{
			return_code = mysql_real_query(connector_ptr->mysql_ptr, sql_query.c_str(), len);
		}
	}
	if (return_code != 0) throw MariaDBQueryException(connector_ptr->mysql_ptr);
}
