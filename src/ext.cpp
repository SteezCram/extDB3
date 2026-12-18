/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#include "ext.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <random>
#include <regex>
#include <sstream>
#include <thread>

#include <boost/algorithm/string.hpp>
#include <boost/asio.hpp>
#include <boost/date_time/posix_time/posix_time.hpp>
#include <boost/property_tree/ini_parser.hpp>

#include "abstract_ext.h"
#include "mariaDB/exceptions.h"
#include "md5/md5.h"

#include "protocols/abstract_protocol.h"
#include "protocols/sql.h"
#include "protocols/sql_custom.h"
#include "protocols/log.h"
#include "spdlog/common.h"
#include "spdlog/spdlog.h"
#include "spdlog/sinks/file_sinks.h"
#include "spdlog/sinks/stdout_sinks.h"

#ifdef _WIN32
#include <windows.h>
#include "spdlog/sinks/wincolor_sink.h"
#else
#include "spdlog/sinks/ansicolor_sink.h"
#endif

#ifdef _MSC_VER
#pragma warning(disable : 4996)
#endif

namespace
{
	inline void safeCopyOutput(char *output, int output_size, const char *src, std::size_t len)
	{
		if (!output || output_size < 0)
		{
			return;
		}
		if (!src || len == 0)
		{
			output[0] = '\0';
			return;
		}
		std::size_t copy_len = std::min(len, static_cast<std::size_t>(output_size));
		std::memcpy(output, src, copy_len);
		output[copy_len] = '\0';
	}

	inline void safeCopyOutput(char *output, int output_size, const char *src)
	{
		safeCopyOutput(output, output_size, src, src ? std::strlen(src) : 0);
	}

	inline void safeCopyOutput(char *output, int output_size, const std::string &src)
	{
		safeCopyOutput(output, output_size, src.data(), src.size());
	}

	inline std::tm getLocalTm(std::time_t t)
	{
		std::tm tm_val = {};
		#ifdef _WIN32
			localtime_s(&tm_val, &t);
		#else
			localtime_r(&t, &tm_val);
		#endif
		return tm_val;
	}

	inline std::string unquoteArmaArg(const char *raw)
	{
		if (!raw)
		{
			return std::string();
		}
		std::string s(raw);
		if (s.size() >= 2 && s.front() == '"' && s.back() == '"')
		{
			std::string unquoted;
			unquoted.reserve(s.size() - 2);
			for (std::size_t i = 1; i + 1 < s.size(); ++i)
			{
				if (s[i] == '"' && (i + 2 < s.size()) && s[i + 1] == '"')
				{
					unquoted.push_back('"');
					++i;
				}
				else
				{
					unquoted.push_back(s[i]);
				}
			}
			return unquoted;
		}
		return s;
	}

	inline int outputToReturnCode(const char *output)
	{
		if (!output)
		{
			return 1;
		}
		if (std::strncmp(output, "[0,", 3) == 0 || std::strcmp(output, "[0]") == 0)
		{
			return 1;
		}
		return 0;
	}
}

Ext::Ext(std::string shared_library_path)
{
	uptime_start = std::chrono::steady_clock::now();
	try
	{
		std::setlocale(LC_ALL, "");
		std::locale::global(std::locale(""));
	}
	catch (const std::exception &)
	{
		std::setlocale(LC_ALL, "C");
		std::locale::global(std::locale::classic());
	}
	std::setlocale(LC_NUMERIC, "C");
	mysql_library_init(0, NULL, NULL);

	try
	{
		bool conf_found = false;
		bool conf_randomized = false;

		std::filesystem::path config_path;

		// extDB3 Shared Library Location
		config_path = shared_library_path;
		config_path = config_path.parent_path();
		config_path /= "extdb3-conf.ini";
		if (std::filesystem::is_regular_file(config_path))
		{
			conf_found = true;
			ext_info.path = config_path.parent_path().string();
		}
		else
		{
			// Search for Randomized Config File
			config_path = config_path.parent_path();
			if (config_path.empty())
			{
				config_path = std::filesystem::current_path();
			}
			if (std::filesystem::is_directory(config_path))
			{
				search(config_path, conf_found, conf_randomized);
			}
		}

		if (conf_found)
		{
			boost::property_tree::ini_parser::read_ini(config_path.string(), ptree);
			ext_info.logger_flush = ptree.get("Log.Flush", true);
			ext_info.console_enabled = ptree.get("Log.Console", ptree.get("Main.Console", false));

			if ((ptree.get("Main.Randomize Config File", false)) && (!conf_randomized))
			{
				const std::string chars("ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890");
				std::random_device rng;
				std::uniform_int_distribution<std::size_t> index_dist(0, chars.size() - 1);

				std::string randomized_filename = "extdb3-conf-";
				for (int i = 0; i < 8; ++i)
				{
					randomized_filename += chars[index_dist(rng)];
				}
				randomized_filename += ".ini";

				std::filesystem::path randomize_configfile_path = config_path.parent_path() / randomized_filename;
				std::filesystem::rename(config_path, randomize_configfile_path);
			}
		}

		#ifdef DEBUG_TESTING
			spdlog::drop("extDB3 Console logger");
			auto console_temp = spdlog::stdout_logger_mt("extDB3 Console logger");
			console.swap(console_temp);
		#elif TEST_APP
			spdlog::drop("extDB3 Console logger");
			auto console_temp = spdlog::stdout_logger_mt("extDB3 Console logger");
			console.swap(console_temp);
		#endif

		// File Logger
		std::time_t t = std::time(nullptr);
		std::tm tm = getLocalTm(t);

		std::filesystem::path log_relative_path(ext_info.path);
		log_relative_path /= "logs";
		log_relative_path /= std::to_string((tm.tm_year + 1900));
		log_relative_path /= std::to_string((tm.tm_mon + 1));
		log_relative_path /= std::to_string(tm.tm_mday);
		ext_info.log_path = log_relative_path.make_preferred().string();
		std::filesystem::create_directories(log_relative_path);
		log_relative_path /= std::to_string(tm.tm_hour) + "-" + std::to_string(tm.tm_min) + "-" + std::to_string(tm.tm_sec);

		spdlog::drop("extDB3 File Logger");
		std::vector<spdlog::sink_ptr> log_sinks;
		auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
			log_relative_path.make_preferred().string(),
			SPDLOG_FILENAME_T("log"),
			1048576 * 100,
			3
		);
		#ifdef DEBUG_LOGGING
			file_sink->set_level(spdlog::level::debug);
		#else
			file_sink->set_level(spdlog::level::info);
		#endif
		log_sinks.push_back(file_sink);

		#ifndef TEST_APP
		if (ext_info.console_enabled)
		{
			#ifdef _WIN32
				if (GetConsoleWindow() == nullptr)
				{
					if (AllocConsole())
					{
						allocated_console = true;
					}
				}
				HWND console_hwnd = GetConsoleWindow();
				if (console_hwnd != nullptr)
				{
					SetConsoleTitleA("extDB3 v" EXTDB_VERSION " - Live Console");
					HMENU sys_menu = GetSystemMenu(console_hwnd, FALSE);
					if (sys_menu != nullptr)
					{
						DeleteMenu(sys_menu, SC_CLOSE, MF_BYCOMMAND);
					}
				}
				FILE *con_out = nullptr;
				FILE *con_err = nullptr;
				freopen_s(&con_out, "CONOUT$", "w", stdout);
				freopen_s(&con_err, "CONOUT$", "w", stderr);

				HANDLE h_stdout = GetStdHandle(STD_OUTPUT_HANDLE);
				if (h_stdout != nullptr && h_stdout != INVALID_HANDLE_VALUE)
				{
					auto color_sink = std::make_shared<spdlog::sinks::wincolor_stdout_sink_mt>();
					color_sink->set_color(spdlog::level::trace, FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
					color_sink->set_color(spdlog::level::debug, FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
					color_sink->set_color(spdlog::level::info, FOREGROUND_GREEN | FOREGROUND_INTENSITY);
					color_sink->set_color(spdlog::level::warn, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
					color_sink->set_color(spdlog::level::err, FOREGROUND_RED | FOREGROUND_INTENSITY);
					color_sink->set_color(spdlog::level::critical, BACKGROUND_RED | FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
					color_sink->set_level(spdlog::level::debug);
					log_sinks.push_back(color_sink);
				}
			#else
				auto color_sink = std::make_shared<spdlog::sinks::ansicolor_sink>(spdlog::sinks::stdout_sink_mt::instance());
				color_sink->set_color(spdlog::level::trace, color_sink->cyan);
				color_sink->set_color(spdlog::level::debug, color_sink->cyan);
				color_sink->set_color(spdlog::level::info, color_sink->green);
				color_sink->set_color(spdlog::level::warn, color_sink->yellow + color_sink->bold);
				color_sink->set_color(spdlog::level::err, color_sink->red + color_sink->bold);
				color_sink->set_color(spdlog::level::critical, color_sink->bold + color_sink->on_red);
				color_sink->set_level(spdlog::level::debug);
				log_sinks.push_back(color_sink);
			#endif
		}
		#endif

		logger = std::make_shared<spdlog::logger>("extDB3 File Logger", log_sinks.begin(), log_sinks.end());
		spdlog::register_logger(logger);

		if (ext_info.logger_flush)
			logger->flush_on(ext_info.console_enabled ? spdlog::level::debug : spdlog::level::info);
		logger->set_level((ext_info.console_enabled) ? spdlog::level::debug : spdlog::level::info);
		#ifdef DEBUG_LOGGING
			logger->set_level(spdlog::level::debug);
		#endif
		logger->set_pattern("%v");

		logger->info("");
		logger->info("extDB3: https://github.com/SteezCram/extDB3/wiki");
		logger->info("extDB3: Version: {0}", EXTDB_VERSION);
		#ifdef __GNUC__
			#ifndef DEBUG_TESTING
				logger->info("extDB3: Linux Version");
			#else
				logger->info("extDB3: Linux Debug Version");
			#endif
		#endif

		#ifdef _MSC_VER
			#ifndef DEBUG_LOGGING
				logger->info("extDB3: Windows Version");
			#else
				logger->info("extDB3: Windows Debug Version");
				logger->info("");
			#endif
		#endif

		#ifdef TEST_APP
			console->info("Welcome to extDB3 Test Application");
			console->info("OutputSize is set to 80 for Test Application, just so it is readable");
			console->info("OutputSize for Arma3 is more like 10k in size ");
			console->info("");
			console->info("Typing test will spam 1:SQL:TEST<1-5>:testing");
			console->info("This is used for poor man stress testing");
			console->info("");
			console->info("Type 'test' for spam test");
			console->info("Type 'quit' to exit");
		#else
			logger->info("Message: All development for extDB3 is done on a Linux Dedicated Server");
			logger->info("Message: If you would like to Donate to extDB3 Development");
			logger->info("Message: https://www.paypal.com/cgi-bin/webscr?cmd=_s-xclick&hosted_button_id=2SUEFTGABTAM2");
			logger->info("Message: Also leave a message if there is any particular feature you would like to see added.");
			logger->info("Message: Thanks for all the people that have donated.");
			logger->info("Message: Torndeco: 18/05/15");
			logger->info("");
			logger->info("Message: This version was modified and include some improvement");
			logger->info("Message: The worker threads limitation was removed");
			logger->info("Message: Steez: 30/10/2020");
			logger->info("");
			logger->info("");
		#endif

		if (!conf_found)
		{
			std::cout << "extDB3: Unable to find extdb3-conf.ini in " << config_path.string() << std::endl;
			logger->critical("extDB3: Unable to find extdb3-conf.ini in {0}", config_path.string());
			std::exit(EXIT_SUCCESS);
		}
		else
		{
			#ifdef DEBUG_TESTING
				console->info("extDB3: Found extdb3-conf.ini");
			#endif
			logger->info("extDB3: Found extdb3-conf.ini");

			if ((ptree.get("Main.Version", 0)) != EXTDB_CONF_VERSION)
			{
				#ifdef DEBUG_TESTING
					console->critical("extDB3: Incompatible Config Version: {0}, Required Version: {1}", (ptree.get("Main.Version", 0)), EXTDB_CONF_VERSION);
				#endif
				logger->critical("extDB3: Incompatible Config Version: {0}, Required Version: {1}", (ptree.get("Main.Version", 0)), EXTDB_CONF_VERSION);
				std::exit(EXIT_SUCCESS);
			}

			ext_info.allow_reset = ptree.get("Main.Allow Reset", false);

			// Start Threads + ASIO
			ext_info.max_threads = ptree.get("Main.Threads", ptree.get("Main.Thread", 0));
			int detected_cpu_cores = static_cast<int>(std::thread::hardware_concurrency());
			if (ext_info.max_threads <= 0)
			{
				// Auto-Detect
				if (detected_cpu_cores > 6)
				{
					ext_info.max_threads = 6;
				}
				else if (detected_cpu_cores <= 2)
				{
					ext_info.max_threads = 2;
				}
				else
				{
					ext_info.max_threads = detected_cpu_cores;
				}
				#ifdef DEBUG_TESTING
					console->info("extDB3: Detected {0} Cores, Setting up {1} Worker Threads", detected_cpu_cores, ext_info.max_threads);
				#endif
				logger->info("extDB3: Detected {0} Cores, Setting up {1} Worker Threads", detected_cpu_cores, ext_info.max_threads);
			}
			else
			{
				// Manual Config
				#ifdef DEBUG_TESTING
					console->info("extDB3: Detected {0} Cores, Setting up {1} Worker Threads (config settings)", detected_cpu_cores, ext_info.max_threads);
				#endif
				logger->info("extDB3: Detected {0} Cores, Setting up {1} Worker Threads (config settings)", detected_cpu_cores, ext_info.max_threads);
			}

			// Setup ASIO Worker Pool
			io_work_ptr.reset(new boost::asio::io_service::work(io_service));
			threads.reserve(static_cast<std::size_t>(ext_info.max_threads));
			for (int i = 0; i < ext_info.max_threads; ++i)
			{
				logger->info("extDB3: ...");
				threads.emplace_back([this]() { io_service.run(); });
			}

			logger->info("");
			logger->info("");

			#ifdef _WIN32
				logger->set_pattern(ext_info.console_enabled ? "[%H:%M:%S:%f] [%l] [T%t] %v" : "[%H:%M:%S:%f %z] [Thread %t] %v");
			#else
				logger->set_pattern(ext_info.console_enabled ? "[%H:%M:%S] [%l] [T%t] %v" : "[%H:%M:%S %z] [Thread %t] %v");
			#endif
			if (ext_info.console_enabled)
			{
				logger->info("extDB3: Live color console enabled (cyan=query, green=info, yellow=warn, red=error)");
			}
		}
	}
	catch (boost::property_tree::ini_parser::ini_parser_error const &e)
	{
		std::cout << "BOOST INI PARSER: " << e.what() << std::endl;
		std::exit(EXIT_FAILURE);
	}
	catch (std::filesystem::filesystem_error const &e)
	{
		std::cout << "FILESYSTEM ERROR: " << e.what() << std::endl;
		std::exit(EXIT_FAILURE);
	}
	catch (spdlog::spdlog_ex& e)
	{
		std::cout << "SPDLOG ERROR: " << e.what() << std::endl;
		std::exit(EXIT_FAILURE);
	}
}


Ext::~Ext(void)
{
	extension_callback.store(nullptr, std::memory_order_release);
	if (logger)
	{
		#ifdef DEBUG_TESTING
			if (console) console->info("extDB3: Closing ...");
		#endif
		logger->info("extDB3: Closing ...");
	}
	stop();
	mariadb_databases.clear();
	mysql_library_end();
	spdlog::drop_all();
	#ifdef _WIN32
		if (allocated_console)
		{
			FreeConsole();
			allocated_console = false;
		}
	#endif
}


void Ext::reset()
{
	stop();
	{
		std::lock_guard<std::mutex> lock(mutex_vec_protocols);
		vec_protocols.clear();
	}
	mariadb_databases.clear();

	// Setup ASIO Worker Pool
	io_service.reset();
	io_work_ptr.reset(new boost::asio::io_service::work(io_service));
	threads.reserve(static_cast<std::size_t>(ext_info.max_threads));
	for (int i = 0; i < ext_info.max_threads; ++i)
	{
		threads.emplace_back([this]() { io_service.run(); });
	}
	{
		std::lock_guard<std::mutex> lock(mutex_mariadb_idle_cleanup_timer);
		mariadb_idle_cleanup_timer.reset(new boost::asio::deadline_timer(io_service));
		mariadb_idle_cleanup_timer->expires_from_now(boost::posix_time::seconds(600));
		mariadb_idle_cleanup_timer->async_wait([this](const boost::system::error_code& ec) { idleCleanup(ec); });
	}
}


void Ext::stop()
{
	{
		std::lock_guard<std::mutex> lock(mutex_mariadb_idle_cleanup_timer);
		if (mariadb_idle_cleanup_timer)
		{
			mariadb_idle_cleanup_timer->cancel();
			mariadb_idle_cleanup_timer.reset(nullptr);
		}
	}
	io_work_ptr.reset(nullptr);
	io_service.stop();
	for (auto &t : threads)
	{
		if (t.joinable())
		{
			t.join();
		}
	}
	threads.clear();
}


void Ext::idleCleanup(const boost::system::error_code& ec)
{
	if (!ec)
	{
		for (auto &dbpool : mariadb_databases)
		{
			dbpool.second.idleCleanup();
		}
		std::lock_guard<std::mutex> lock(mutex_mariadb_idle_cleanup_timer);
		if (mariadb_idle_cleanup_timer)
		{
			mariadb_idle_cleanup_timer->expires_from_now(boost::posix_time::seconds(300));
			mariadb_idle_cleanup_timer->async_wait([this](const boost::system::error_code& next_ec) { idleCleanup(next_ec); });
		}
	}
}


void Ext::search(std::filesystem::path &config_path, bool &conf_found, bool &conf_randomized)
{
	std::regex expression("extdb3-conf.*ini");
	for (const auto &entry : std::filesystem::directory_iterator(config_path))
	{
		if (std::filesystem::is_regular_file(entry.path()))
		{
			if (std::regex_search(entry.path().filename().string(), expression))
			{
				conf_found = true;
				conf_randomized = true;
				config_path = entry.path();
				ext_info.path = config_path.parent_path().string();
				break;
			}
		}
	}
}


void Ext::connectDatabase(char *output, int output_size, const std::string &database_conf, const std::string &database_id)
// Connection to Database, database_id used when connecting to multiple different databases.
{
	if (mariadb_databases.count(database_id) > 0)
	{
		#ifdef DEBUG_TESTING
			console->warn("extDB3: Already Connected to Database");
		#endif
		logger->warn("extDB3: Already Connected to a Database");
		safeCopyOutput(output, output_size, "[0,\"Already Connected to Database\"]");
	}
	else
	{
		auto listAvailableSections = [this]() -> std::string {
			std::string available;
			for (const auto &entry : ptree)
			{
				if (entry.first == "Main" || entry.first == "Log")
				{
					continue;
				}
				if (!available.empty())
				{
					available += ", ";
				}
				available += "[" + entry.first + "]";
			}
			return available.empty() ? "none" : available;
		};

		if (database_conf.empty() || !ptree.get_child_optional(database_conf))
		{
			std::string available = listAvailableSections();
			safeCopyOutput(output, output_size, "[0,\"Database Config Error\"]");
			#ifdef DEBUG_TESTING
				console->error("extDB3: Config Error: Database section [{0}] not found in extdb3-conf.ini (available: {1})", database_conf, available);
			#endif
			logger->error("extDB3: Config Error: Database section [{0}] not found in extdb3-conf.ini (available: {1})", database_conf, available);
			return;
		}

		try
		{
			std::string ip = ptree.get<std::string>(database_conf + ".IP");
			unsigned int port = ptree.get<unsigned int>(database_conf + ".Port");
			std::string username = ptree.get<std::string>(database_conf + ".Username");
			std::string password = ptree.get<std::string>(database_conf + ".Password");
			std::string database = ptree.get<std::string>(database_conf + ".Database");
			bool ssl = ptree.get<bool>(database_conf + ".SSL", false);
			bool ssl_verify = ptree.get<bool>(database_conf + ".SSL Verify", false);
			std::string ssl_ca = ptree.get<std::string>(database_conf + ".SSL CA", "");
			std::string ssl_cert = ptree.get<std::string>(database_conf + ".SSL Cert", "");
			std::string ssl_key = ptree.get<std::string>(database_conf + ".SSL Key", "");

			MariaDBPool *database_pool = &mariadb_databases[database_id];
			database_pool->init(ip, port, username, password, database, ssl, ssl_verify, ssl_ca, ssl_cert, ssl_key);

			{
				std::lock_guard<std::mutex> lock(mutex_mariadb_idle_cleanup_timer);
				if (!mariadb_idle_cleanup_timer)
				{
					mariadb_idle_cleanup_timer.reset(new boost::asio::deadline_timer(io_service));
					mariadb_idle_cleanup_timer->expires_from_now(boost::posix_time::seconds(600));
					mariadb_idle_cleanup_timer->async_wait([this](const boost::system::error_code& ec) { idleCleanup(ec); });
				}
			}
			safeCopyOutput(output, output_size, "[1]");
		}
		catch (boost::property_tree::ptree_bad_path &e)
		{
			safeCopyOutput(output, output_size, "[0,\"Database Config Error\"]");
			mariadb_databases.erase(database_id);
			#ifdef DEBUG_TESTING
				console->error("extDB3: Config Error: [{0}]: {1}", database_conf, e.what());
			#endif
			logger->error("extDB3: Config Error: [{0}]: {1}", database_conf, e.what());
		}
		catch (boost::property_tree::ptree_bad_data &e)
		{
			safeCopyOutput(output, output_size, "[0,\"Database Config Error\"]");
			mariadb_databases.erase(database_id);
			#ifdef DEBUG_TESTING
				console->error("extDB3: Config Error: [{0}]: Invalid value: {1}", database_conf, e.what());
			#endif
			logger->error("extDB3: Config Error: [{0}]: Invalid value: {1}", database_conf, e.what());
		}
		catch (MariaDBConnectorException &e)
		{
			safeCopyOutput(output, output_size, "[0,\"Database Connection Error\"]");
			mariadb_databases.erase(database_id);
			#ifdef DEBUG_TESTING
				console->error("extDB3: MariaDBConnectorException: {0}: {1}", database_conf, e.what());
			#endif
			logger->error("extDB3: MariaDBConnectorException: {0}: {1}", database_conf, e.what());
		}
	}
}


void Ext::addProtocol(char *output, int output_size, const std::string &database_id, const std::string &protocol, const std::string &protocol_name, const std::string &init_data)
{
	std::lock_guard<std::mutex> lock(mutex_vec_protocols);
	auto foo = (std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; }));
	if (foo != vec_protocols.end())
	{
		safeCopyOutput(output, output_size, "[0,\"Error Protocol Name Already Taken\"]");
		logger->warn("extDB3: Error Protocol Name Already Taken: {0}", protocol_name);
	}
	else
	{
		bool status = true;
		protocol_struct protocol_data;
		protocol_data.name = protocol_name;
		if (database_id.empty())
		{
			if (boost::algorithm::iequals(protocol, std::string("LOG")) == 1)
			{
				protocol_data.protocol.reset(new LOG());
			}
			else
			{
				status = false;
				safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
				logger->warn("extDB3: Failed to Load Unknown Protocol: {0}", protocol);
			}
		}
		else
		{
			if (boost::algorithm::iequals(protocol, std::string("SQL")) == 1)
			{
				protocol_data.protocol.reset(new SQL());
			}
			else if (boost::algorithm::iequals(protocol, std::string("SQL_CUSTOM")) == 1)
			{
				protocol_data.protocol.reset(new SQL_CUSTOM());
			}
			else
			{
				status = false;
				safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
				logger->warn("extDB3: Failed to Load Unknown Protocol: {0}", protocol);
			}
		}

		if (status)
		{
			if (protocol_data.protocol->init(this, database_id, init_data))
			{
				vec_protocols.push_back(std::move(protocol_data));
				safeCopyOutput(output, output_size, "[1]");
			}
			else
			{
				safeCopyOutput(output, output_size, "[0,\"Failed to Load Protocol\"]");
				logger->warn("extDB3: Failed to Load Protocol: {0}", protocol);
			}
		}
	}
}


void Ext::getSinglePartResult_mutexlock(char *output, const int &output_size, const unsigned long &unique_id)
// Gets Result String from unordered map array -- Result Format == Single-Message
//   If <=, then sends output to arma, and removes entry from unordered map array
//   If >, sends [5] to indicate MultiPartResult
{
	std::lock_guard<std::mutex> lock(mutex_results);

	auto const_itr = stored_results.find(unique_id);
	if (const_itr == stored_results.end())
	{
		safeCopyOutput(output, output_size, "");
	}
	else
	{
		if (const_itr->second.wait)
		{
			safeCopyOutput(output, output_size, "[3]");
		}
		else if (output_size > 0 && const_itr->second.message.length() > static_cast<std::size_t>(output_size))
		{
			safeCopyOutput(output, output_size, "[5]");
		}
		else
		{
			safeCopyOutput(output, output_size, const_itr->second.message);
			stored_results.erase(const_itr);
		}
	}
}


void Ext::getMultiPartResult_mutexlock(char *output, const int &output_size, const unsigned long &unique_id)
// Gets Result String from unordered map array -- Result Format = Multi-Message
//   If length of String = 0, sends arma "", and removes entry from unordered map array
//   If <=, then sends output to arma
//   If >, then sends one part to arma + stores rest.
{
	std::lock_guard<std::mutex> lock(mutex_results);

	auto const_itr = stored_results.find(unique_id);
	if (const_itr == stored_results.end())
	{
		safeCopyOutput(output, output_size, "");
	}
	else if (const_itr->second.wait)
	{
		safeCopyOutput(output, output_size, "[3]");
	}
	else if (const_itr->second.message.empty())
	{
		stored_results.erase(const_itr);
		safeCopyOutput(output, output_size, "");
	}
	else
	{
		if (output_size > 0 && const_itr->second.message.length() > static_cast<std::size_t>(output_size))
		{
			safeCopyOutput(output, output_size, const_itr->second.message.substr(0, static_cast<std::size_t>(output_size)));
			const_itr->second.message = const_itr->second.message.substr(static_cast<std::size_t>(output_size));
		}
		else
		{
			safeCopyOutput(output, output_size, const_itr->second.message);
			const_itr->second.message.clear();
		}
	}
}


const unsigned long Ext::saveResult_mutexlock(const resultData &result_data)
// Stores Result String and returns Unique ID, used by SYNC Calls where message > outputsize
{
	std::lock_guard<std::mutex> lock(mutex_results);
	const unsigned long unique_id = unique_id_counter++;
	stored_results[unique_id] = result_data;
	stored_results[unique_id].wait = false;
	return unique_id;
}


void Ext::saveResult_mutexlock(const unsigned long &unique_id, const resultData &result_data)
// Stores Result String for Unique ID
{
	std::lock_guard<std::mutex> lock(mutex_results);
	stored_results[unique_id] = result_data;
	stored_results[unique_id].wait = false;
}


void Ext::saveResult_mutexlock(std::vector<unsigned long> &unique_ids, const resultData &result_data)
// Stores Result for multiple Unique IDs
{
	std::lock_guard<std::mutex> lock(mutex_results);
	for (auto &unique_id : unique_ids)
	{
		stored_results[unique_id] = result_data;
		stored_results[unique_id].wait = false;
	}
}


void Ext::syncCallProtocol(char *output, const int &output_size, std::string &input_str)
// Sync callPlugin
{
	const std::string::size_type found = input_str.find(":", 2);

	if ((found == std::string::npos) || (found == (call_extension_input_str_length - 1)))
	{
		safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
		logger->error("extDB3: Invalid Format: {0}", input_str);
	}
	else
	{
		std::string protocol_name = input_str.substr(2, (found - 2));
		AbstractProtocol *protocol_ptr = nullptr;
		{
			std::lock_guard<std::mutex> lock(mutex_vec_protocols);
			auto const_itr = std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; });
			if (const_itr != vec_protocols.end())
			{
				protocol_ptr = const_itr->protocol.get();
			}
		}

		if (!protocol_ptr)
		{
			safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
		}
		else
		{
			resultData result_data;
			if (output_size > 0)
			{
				result_data.message.reserve(static_cast<std::size_t>(output_size));
			}

			protocol_ptr->callProtocol(input_str.substr(found + 1), result_data.message, false);
			if (output_size > 0 && result_data.message.length() <= static_cast<std::size_t>(output_size))
			{
				safeCopyOutput(output, output_size, result_data.message);
			}
			else
			{
				const unsigned long unique_id = saveResult_mutexlock(result_data);
				safeCopyOutput(output, output_size, "[2,\"" + std::to_string(unique_id) + "\"]");
			}
		}
	}
}


void Ext::onewayCallProtocol(std::string input_str)
// ASync callProtocol
{
	const std::string::size_type found = input_str.find(":", 2);
	if ((found == std::string::npos) || (found == (input_str.size() - 1)))
	{
		logger->error("extDB3: Invalid Format: {0}", input_str);
	}
	else
	{
		std::string protocol_name = input_str.substr(2, (found - 2));
		AbstractProtocol *protocol_ptr = nullptr;
		{
			std::lock_guard<std::mutex> lock(mutex_vec_protocols);
			auto const_itr = std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; });
			if (const_itr != vec_protocols.end())
			{
				protocol_ptr = const_itr->protocol.get();
			}
		}
		if (protocol_ptr)
		{
			resultData result_data;
			protocol_ptr->callProtocol(input_str.substr(found + 1), result_data.message, true);
		}
	}
}


void Ext::asyncCallProtocol(const int &output_size, const std::string &protocol_name, const std::string &data, const unsigned long unique_id)
// ASync + Save callProtocol
{
	resultData result_data;
	if (output_size > 0)
	{
		result_data.message.reserve(static_cast<std::size_t>(output_size));
	}

	AbstractProtocol *protocol_ptr = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex_vec_protocols);
		auto const_itr = std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; });
		if (const_itr != vec_protocols.end())
		{
			protocol_ptr = const_itr->protocol.get();
		}
	}

	if (!protocol_ptr)
	{
		result_data.message = "[0,\"Error Unknown Protocol\"]";
		saveResult_mutexlock(unique_id, result_data);
		return;
	}

	if (protocol_ptr->callProtocol(data, result_data.message, true, unique_id))
	{
		saveResult_mutexlock(unique_id, result_data);
	}
}


void Ext::registerCallback(ExtensionCallbackFn callback)
{
	extension_callback.store(callback, std::memory_order_release);
	if (logger && callback)
	{
		logger->info("extDB3: Registered native ExtensionCallback");
	}
}


bool Ext::hasCallback() const
{
	return extension_callback.load(std::memory_order_acquire) != nullptr;
}


bool Ext::emitCallback(const std::string &function, const std::string &data)
{
	ExtensionCallbackFn cb = extension_callback.load(std::memory_order_acquire);
	if (!cb)
	{
		return false;
	}
	for (int attempt = 0; attempt < 200; ++attempt)
	{
		int rc = cb("extDB3", function.c_str(), data.c_str());
		if (rc >= 0)
		{
			return true;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
		cb = extension_callback.load(std::memory_order_acquire);
		if (!cb)
		{
			return false;
		}
	}
	return false;
}


void Ext::asyncCallbackProtocol(int output_size, const std::string &protocol_name, const std::string &data, unsigned long unique_id, const std::string &callback_name)
{
	resultData result_data;
	if (output_size > 0)
	{
		result_data.message.reserve(static_cast<std::size_t>(output_size));
	}

	AbstractProtocol *protocol_ptr = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex_vec_protocols);
		auto const_itr = std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; });
		if (const_itr != vec_protocols.end())
		{
			protocol_ptr = const_itr->protocol.get();
		}
	}

	if (!protocol_ptr)
	{
		emitCallback(callback_name, "[" + std::to_string(unique_id) + ",[0,\"Error Unknown Protocol\"]]");
		return;
	}

	if (!protocol_ptr->callProtocol(data, result_data.message, true, unique_id))
	{
		return;
	}

	const std::size_t max_cb_bytes = (output_size > 0) ? static_cast<std::size_t>(output_size) : 10000;
	std::string envelope = "[" + std::to_string(unique_id) + "," + result_data.message + "]";
	if (envelope.size() <= max_cb_bytes && emitCallback(callback_name, envelope))
	{
		return;
	}

	// Result exceeded callback buffer or queue was saturated: stage for multipart 5:<id> fetch and notify
	saveResult_mutexlock(unique_id, result_data);
	emitCallback(callback_name, "[" + std::to_string(unique_id) + ",[5]]");
}


void Ext::syncCallProtocolArgs(char *output, const int &output_size, const std::string &protocol_name, const std::vector<std::string> &proto_args)
{
	AbstractProtocol *protocol_ptr = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex_vec_protocols);
		auto const_itr = std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; });
		if (const_itr != vec_protocols.end())
		{
			protocol_ptr = const_itr->protocol.get();
		}
	}

	if (!protocol_ptr)
	{
		safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
		return;
	}

	resultData result_data;
	if (output_size > 0)
	{
		result_data.message.reserve(static_cast<std::size_t>(output_size));
	}

	protocol_ptr->callProtocolArgs(proto_args, result_data.message, false);
	if (output_size > 0 && result_data.message.length() <= static_cast<std::size_t>(output_size))
	{
		safeCopyOutput(output, output_size, result_data.message);
	}
	else
	{
		const unsigned long unique_id = saveResult_mutexlock(result_data);
		safeCopyOutput(output, output_size, "[2,\"" + std::to_string(unique_id) + "\"]");
	}
}


void Ext::onewayCallProtocolArgs(const std::string &protocol_name, std::vector<std::string> proto_args)
{
	AbstractProtocol *protocol_ptr = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex_vec_protocols);
		auto const_itr = std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; });
		if (const_itr != vec_protocols.end())
		{
			protocol_ptr = const_itr->protocol.get();
		}
	}
	if (protocol_ptr)
	{
		resultData result_data;
		protocol_ptr->callProtocolArgs(proto_args, result_data.message, true);
	}
}


void Ext::asyncCallProtocolArgs(int output_size, const std::string &protocol_name, std::vector<std::string> proto_args, unsigned long unique_id)
{
	resultData result_data;
	if (output_size > 0)
	{
		result_data.message.reserve(static_cast<std::size_t>(output_size));
	}

	AbstractProtocol *protocol_ptr = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex_vec_protocols);
		auto const_itr = std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; });
		if (const_itr != vec_protocols.end())
		{
			protocol_ptr = const_itr->protocol.get();
		}
	}

	if (!protocol_ptr)
	{
		result_data.message = "[0,\"Error Unknown Protocol\"]";
		saveResult_mutexlock(unique_id, result_data);
		return;
	}

	if (protocol_ptr->callProtocolArgs(proto_args, result_data.message, true, unique_id))
	{
		saveResult_mutexlock(unique_id, result_data);
	}
}


void Ext::asyncCallbackProtocolArgs(int output_size, const std::string &protocol_name, std::vector<std::string> proto_args, unsigned long unique_id, const std::string &callback_name)
{
	resultData result_data;
	if (output_size > 0)
	{
		result_data.message.reserve(static_cast<std::size_t>(output_size));
	}

	AbstractProtocol *protocol_ptr = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex_vec_protocols);
		auto const_itr = std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; });
		if (const_itr != vec_protocols.end())
		{
			protocol_ptr = const_itr->protocol.get();
		}
	}

	if (!protocol_ptr)
	{
		emitCallback(callback_name, "[" + std::to_string(unique_id) + ",[0,\"Error Unknown Protocol\"]]");
		return;
	}

	if (!protocol_ptr->callProtocolArgs(proto_args, result_data.message, true, unique_id))
	{
		return;
	}

	const std::size_t max_cb_bytes = (output_size > 0) ? static_cast<std::size_t>(output_size) : 10000;
	std::string envelope = "[" + std::to_string(unique_id) + "," + result_data.message + "]";
	if (envelope.size() <= max_cb_bytes && emitCallback(callback_name, envelope))
	{
		return;
	}

	saveResult_mutexlock(unique_id, result_data);
	emitCallback(callback_name, "[" + std::to_string(unique_id) + ",[5]]");
}


void Ext::getUPTime(std::string &token, std::string &result)
{
	uptime_current = std::chrono::steady_clock::now();
	auto uptime_diff = uptime_current - uptime_start;
	if (token == "MINUTES")
	{
		result = std::to_string(std::chrono::duration_cast<std::chrono::minutes>(uptime_diff).count());
	}
	else if (token == "HOURS")
	{
		result = std::to_string(std::chrono::duration_cast<std::chrono::hours>(uptime_diff).count());
	}
	else if (token == "SECONDS")
	{
		result = std::to_string(std::chrono::duration_cast<std::chrono::seconds>(uptime_diff).count());
	}
	else
	{
		result = "[0,\"Error Invalid Format\"]";
		#ifdef DEBUG_TESTING
			console->info("extDB3: getUPTime: invalid input: {0}", token);
		#endif
		logger->info("extDB3: getUPTime: invalid input: {0}", token);
	}
}


void Ext::getUPTime2(std::string &token, std::string &result)
{
	uptime_current = std::chrono::steady_clock::now();
	auto uptime_diff = uptime_current - uptime_start;
	if (token == "MINUTES")
	{
		result = "[1," + std::to_string(std::chrono::duration_cast<std::chrono::minutes>(uptime_diff).count()) + "]";
	}
	else if (token == "HOURS")
	{
		result = "[1," + std::to_string(std::chrono::duration_cast<std::chrono::hours>(uptime_diff).count()) + "]";
	}
	else if (token == "SECONDS")
	{
		result = "[1," + std::to_string(std::chrono::duration_cast<std::chrono::seconds>(uptime_diff).count()) + "]";
	}
	else
	{
		result = "[0,\"Error Invalid Format\"]";
		#ifdef DEBUG_TESTING
			console->info("extDB3: getUPTime: invalid input: {0}", token);
		#endif
		logger->info("extDB3: getUPTime: invalid input: {0}", token);
	}
}


void Ext::getDateAdd(std::string &token, std::string &token2, std::string &result)
{
	try
	{
		if (token.length() > 2 && token.front() == '[' && token.back() == ']')
		{
			token.erase(0, 1);
			token.pop_back();
			std::vector<std::string> vec;
			boost::split(vec, token, boost::is_any_of(","));

			if (vec.size() == 6)
			{
				int year = std::stoi(vec[0], nullptr) - 1900;
				int month = std::stoi(vec[1], nullptr) - 1;
				int day = std::stoi(vec[2], nullptr);
				int hour = std::stoi(vec[3], nullptr);
				int minute = std::stoi(vec[4], nullptr);
				int second = std::stoi(vec[5], nullptr);

				struct tm ptime_tm = {};
				ptime_tm.tm_sec = second;
				ptime_tm.tm_min = minute;
				ptime_tm.tm_hour = hour;
				ptime_tm.tm_mday = day;
				ptime_tm.tm_mon = month;
				ptime_tm.tm_year = year;
				boost::posix_time::ptime ptime = boost::posix_time::ptime_from_tm(ptime_tm);

				if (token2.length() > 2 && token2.front() == '[' && token2.back() == ']')
				{
					token2.erase(0, 1);
					token2.pop_back();
					std::vector<std::string> diff_vec;
					boost::split(diff_vec, token2, boost::is_any_of(","));
					if (diff_vec.size() == 4)
					{
						int hours = std::stoi(diff_vec[0], nullptr) * 24;
						hours = hours + std::stoi(diff_vec[1], nullptr);
						int minutes = std::stoi(diff_vec[2], nullptr);
						int seconds = std::stoi(diff_vec[3], nullptr);

						boost::posix_time::time_duration diff(hours, minutes, seconds, 0);
						ptime = ptime + diff;

						auto *facet = new boost::posix_time::time_facet();
						facet->format("[1,[%Y,%m,%d,%H,%M,%S]]");
						std::stringstream ss2;
						ss2.imbue(std::locale(std::locale::classic(), facet));
						ss2 << ptime;
						result = ss2.str();
					}
					else
					{
						result = "[0,\"Error Invalid Format\"]";
						#ifdef DEBUG_TESTING
							console->info("extDB3: addDate: invalid input: {0}", token2);
						#endif
						logger->info("extDB3: addDate: invalid input: {0}", token2);
					}
				}
				else
				{
					result = "[0,\"Error Invalid Format\"]";
					#ifdef DEBUG_TESTING
						console->info("extDB3: addDate: invalid input: {0}", token2);
					#endif
					logger->info("extDB3: addDate: invalid input: {0}", token2);
				}
			}
			else
			{
				result = "[0,\"Error Invalid Format\"]";
				#ifdef DEBUG_TESTING
					console->info("extDB3: addDate: invalid input: {0}", token);
				#endif
				logger->info("extDB3: addDate: invalid input: {0}", token);
			}
		}
		else
		{
			result = "[0,\"Error Invalid Format\"]";
		}
	}
	catch (std::exception const &e)
	{
		result = "[0,\"Error Invalid Format\"]";
		#ifdef DEBUG_TESTING
			console->info("extDB3: addDate: stdException: {0}", e.what());
		#endif
		logger->info("extDB3: addDate: stdException: {0}", e.what());
	}
}


void Ext::getBeGuid(const std::string &steam_id, std::string &result)
{
	std::string guid;
	if (steamIdToBeGuid(steam_id, guid))
	{
		result = "[1,\"" + guid + "\"]";
	}
	else
	{
		result = "[0,\"Error Invalid SteamID\"]";
		logger->warn("extDB3: BEGUID: invalid SteamID input: {0}", steam_id);
	}
}


void Ext::getLocalTime(std::string &result)
{
	boost::posix_time::ptime ptime = boost::posix_time::second_clock::local_time();
	std::stringstream stream;
	auto *facet = new boost::posix_time::time_facet();
	facet->format("[1,[%Y,%m,%d,%H,%M,%S]]");
	stream.imbue(std::locale(std::locale::classic(), facet));
	stream << ptime;
	result = stream.str();
}


void Ext::getLocalTime(std::string &input_str, std::string &result)
{
	try
	{
		boost::posix_time::ptime ptime = boost::posix_time::second_clock::local_time();

		if (!(input_str.empty()))
		{
			if (input_str[0] == '[')
			{
				if (input_str.length() < 2 || input_str.back() != ']')
				{
					result = "[0,\"ERROR\"]";
					return;
				}
				input_str.erase(0, 1);
				input_str.pop_back();

				std::vector<std::string> tokens;
				boost::split(tokens, input_str, boost::is_any_of(","));
				for (unsigned int i = 0; i < tokens.size(); i++)
				{
					int offset = std::stoi(tokens[i]);
					switch (i)
					{
						case 0:
							break;
						case 1:
							break;
						case 2:
							ptime += boost::posix_time::hours(offset * 24);
							break;
						case 3:
							ptime += boost::posix_time::hours(offset);
							break;
						case 4:
							ptime += boost::posix_time::minutes(offset);
							break;
						case 5:
							ptime += boost::posix_time::seconds(offset);
							break;
						default:
							break;
					}
				}
			}
			else
			{
				int offset = std::stoi(input_str);
				ptime += boost::posix_time::hours(offset);
			}
		}

		std::stringstream stream;
		auto *facet = new boost::posix_time::time_facet();
		facet->format("[1,[%Y,%m,%d,%H,%M,%S]]");
		stream.imbue(std::locale(std::locale::classic(), facet));
		stream << ptime;
		result = stream.str();
	}
	catch (std::exception&)
	{
		result = "[0,\"ERROR\"]";
	}
}


void Ext::getUTCTime(std::string &result)
{
	try
	{
		boost::posix_time::ptime ptime = boost::posix_time::second_clock::universal_time();

		std::stringstream stream;
		auto *facet = new boost::posix_time::time_facet();
		facet->format("[1,[%Y,%m,%d,%H,%M,%S]]");
		stream.imbue(std::locale(std::locale::classic(), facet));
		stream << ptime;
		result = stream.str();
	}
	catch (std::exception&)
	{
		result = "[0,\"ERROR\"]";
	}
}


void Ext::getUTCTime(std::string &input_str, std::string &result)
{
	try
	{
		boost::posix_time::ptime ptime = boost::posix_time::second_clock::universal_time();

		if (!(input_str.empty()))
		{
			if (input_str[0] == '[')
			{
				if (input_str.length() < 2 || input_str.back() != ']')
				{
					result = "[0,\"ERROR\"]";
					return;
				}
				input_str.erase(0, 1);
				input_str.pop_back();

				std::vector<std::string> tokens;
				boost::split(tokens, input_str, boost::is_any_of(","));
				for (unsigned int i = 0; i < tokens.size(); i++)
				{
					int offset = std::stoi(tokens[i]);
					switch (i)
					{
						case 0:
							break;
						case 1:
							break;
						case 2:
							ptime += boost::posix_time::hours(offset * 24);
							break;
						case 3:
							ptime += boost::posix_time::hours(offset);
							break;
						case 4:
							ptime += boost::posix_time::minutes(offset);
							break;
						case 5:
							ptime += boost::posix_time::seconds(offset);
							break;
						default:
							break;
					}
				}
			}
			else
			{
				int offset = std::stoi(input_str);
				ptime += boost::posix_time::hours(offset);
			}
		}

		std::stringstream stream;
		auto *facet = new boost::posix_time::time_facet();
		facet->format("[1,[%Y,%m,%d,%H,%M,%S]]");
		stream.imbue(std::locale(std::locale::classic(), facet));
		stream << ptime;
		result = stream.str();
	}
	catch (std::exception&)
	{
		result = "[0,\"ERROR\"]";
	}
}


void Ext::callExtension(char *output, const int &output_size, const char *function)
{
	try
	{
		#ifdef DEBUG_LOGGING
			logger->info("extDB3: Input from Server: {0}", std::string(function));
		#endif

		std::string input_str(function ? function : "");
		call_extension_input_str_length = input_str.length();

		if (call_extension_input_str_length <= 2)
		{
			safeCopyOutput(output, output_size, "[0,\"Error Invalid Message\"]");
			logger->info("extDB3: Invalid Message: {0}", input_str);
		}
		else
		{
			switch (input_str[0])
			{
				case '1': // ASYNC
				{
					io_service.post([this, payload = std::move(input_str)]() mutable {
						onewayCallProtocol(std::move(payload));
					});
					break;
				}
				case '2': // ASYNC + SAVE
				{
					const std::string::size_type found = input_str.find(":", 2);
					if ((found == std::string::npos) || (found == (call_extension_input_str_length - 1)))
					{
						safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
						logger->error("extDB3: Error Invalid Format: {0}", input_str);
					}
					else
					{
						const std::string protocol_name = input_str.substr(2, (found - 2));
						bool protocol_exists = false;
						{
							std::lock_guard<std::mutex> lock(mutex_vec_protocols);
							protocol_exists = (std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; }) != vec_protocols.end());
						}

						if (protocol_exists)
						{
							unsigned long unique_id;
							{
								std::lock_guard<std::mutex> lock(mutex_results);
								unique_id = unique_id_counter++;
								stored_results[unique_id].wait = true;
							}
							std::string data_payload = input_str.substr(found + 1);
							io_service.post([this, output_size, protocol_name, data_payload = std::move(data_payload), unique_id]() {
								asyncCallProtocol(output_size, protocol_name, data_payload, unique_id);
							});
							safeCopyOutput(output, output_size, "[2,\"" + std::to_string(unique_id) + "\"]");
						}
						else
						{
							safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
							logger->error("extDB3: Error Unknown Protocol: {0}  Input String: {1}", protocol_name, input_str);
						}
					}
					break;
				}
				case '3': // ASYNC + CALLBACK
				{
					if (!hasCallback())
					{
						safeCopyOutput(output, output_size, "[0,\"Error Callback Not Registered\"]");
						logger->warn("extDB3: Async callback requested but RVExtensionRegisterCallback was not registered");
						break;
					}
					const std::string::size_type found = input_str.find(":", 2);
					if ((found == std::string::npos) || (found == (call_extension_input_str_length - 1)))
					{
						safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
						logger->error("extDB3: Error Invalid Format: {0}", input_str);
					}
					else
					{
						const std::string protocol_name = input_str.substr(2, (found - 2));
						bool protocol_exists = false;
						{
							std::lock_guard<std::mutex> lock(mutex_vec_protocols);
							protocol_exists = (std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; }) != vec_protocols.end());
						}

						if (protocol_exists)
						{
							unsigned long unique_id;
							{
								std::lock_guard<std::mutex> lock(mutex_results);
								unique_id = unique_id_counter++;
							}
							std::string data_payload = input_str.substr(found + 1);
							io_service.post([this, output_size, protocol_name, data_payload = std::move(data_payload), unique_id]() {
								asyncCallbackProtocol(output_size, protocol_name, data_payload, unique_id, "extDB3_async");
							});
							safeCopyOutput(output, output_size, "[2,\"" + std::to_string(unique_id) + "\"]");
						}
						else
						{
							safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
							logger->error("extDB3: Error Unknown Protocol: {0}  Input String: {1}", protocol_name, input_str);
						}
					}
					break;
				}
				case '4': // GET -- Single-Part Message Format
				{
					const unsigned long unique_id = std::strtoul(input_str.substr(2).c_str(), NULL, 10);
					getSinglePartResult_mutexlock(output, output_size, unique_id);
					break;
				}
				case '5': // GET -- Multi-Part Message Format
				{
					const unsigned long unique_id = std::strtoul(input_str.substr(2).c_str(), NULL, 10);
					getMultiPartResult_mutexlock(output, output_size, unique_id);
					break;
				}
				case '0': // SYNC
				{
					syncCallProtocol(output, output_size, input_str);
					break;
				}
				case '9': // SYSTEM CALLS / SETUP
				{
					std::vector<std::string> tokens;
					boost::split(tokens, input_str, boost::is_any_of(":"));

					if (ext_info.extDB_lock)
					{
						switch (tokens.size())
						{
							case 4:
								if (tokens[1] == "DATEADD")
								{
									std::string result;
									getDateAdd(tokens[2], tokens[3], result);
									safeCopyOutput(output, output_size, result);
								}
								else
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
								break;
							case 3:
								if (tokens[1] == "UPTIME2")
								{
									std::string result;
									getUPTime2(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "UPTIME")
								{
									std::string result;
									getUPTime(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "LOCAL_TIME")
								{
									std::string result;
									getLocalTime(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "UTC_TIME")
								{
									std::string result;
									getUTCTime(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "BEGUID")
								{
									std::string result;
									getBeGuid(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "UNLOCK")
								{
									safeCopyOutput(output, output_size, "[0]");
									if (!(ext_info.extDB_lockCode.empty()))
									{
										if (tokens[2] == ext_info.extDB_lockCode)
										{
											safeCopyOutput(output, output_size, "[1]");
											logger->info("extDB3: UnLocked");
											ext_info.extDB_lockCode.clear();
											ext_info.extDB_lock = false;
										}
									}
								}
								else
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
								break;
							case 2:
								if (tokens[1] == "LOCAL_TIME")
								{
									std::string result;
									getLocalTime(result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "UTC_TIME")
								{
									std::string result;
									getUTCTime(result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "UNLOCK")
								{
									safeCopyOutput(output, output_size, "[0]");
								}
								else if (tokens[1] == "LOCK_STATUS")
								{
									safeCopyOutput(output, output_size, "[1]");
								}
								else if (tokens[1] == "CALLBACK_STATUS")
								{
									safeCopyOutput(output, output_size, hasCallback() ? "[1]" : "[0]");
								}
								else if (tokens[1] == "VERSION")
								{
									safeCopyOutput(output, output_size, EXTDB_VERSION);
								}
								else
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
								break;
							default:
								safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
								logger->error("extDB3: Error Invalid Format: {0}", input_str);
						}
					}
					else
					{
						switch (tokens.size())
						{
							case 2:
								if (tokens[1] == "LOCAL_TIME")
								{
									std::string result;
									getLocalTime(result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "UTC_TIME")
								{
									std::string result;
									getUTCTime(result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "LOCK")
								{
									ext_info.extDB_lock = true;
									safeCopyOutput(output, output_size, "[1]");
									logger->info("extDB3: Locked");
								}
								else if (tokens[1] == "LOCK_STATUS")
								{
									safeCopyOutput(output, output_size, "[0]");
								}
								else if (tokens[1] == "CALLBACK_STATUS")
								{
									safeCopyOutput(output, output_size, hasCallback() ? "[1]" : "[0]");
								}
								else if (tokens[1] == "UNLOCK")
								{
									safeCopyOutput(output, output_size, "[1]");
								}
								else if (tokens[1] == "RESET")
								{
									if (ext_info.allow_reset)
									{
										reset();
										safeCopyOutput(output, output_size, "[1]");
									}
									else
									{
										safeCopyOutput(output, output_size, "[0]");
									}
								}
								else if (tokens[1] == "VERSION")
								{
									safeCopyOutput(output, output_size, EXTDB_VERSION);
								}
								else if (tokens[1] == "OUTPUTSIZE")
								{
									std::string outputsize_str(std::to_string(output_size));
									safeCopyOutput(output, output_size, outputsize_str);
									logger->info("extDB3: Output Size: {0}", outputsize_str);
								}
								else
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
								break;
							case 3:
								if (tokens[1] == "UPTIME2")
								{
									std::string result;
									getUPTime2(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "UPTIME")
								{
									std::string result;
									getUPTime(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "LOCAL_TIME")
								{
									std::string result;
									getLocalTime(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "UTC_TIME")
								{
									std::string result;
									getUTCTime(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "BEGUID")
								{
									std::string result;
									getBeGuid(tokens[2], result);
									safeCopyOutput(output, output_size, result);
								}
								else if (tokens[1] == "ADD_DATABASE")
								{
									connectDatabase(output, output_size, tokens[2], tokens[2]);
								}
								else if (tokens[1] == "LOCK")
								{
									ext_info.extDB_lock = true;
									ext_info.extDB_lockCode = tokens[2];
									safeCopyOutput(output, output_size, "[1]");
									logger->info("extDB3: Locked");
								}
								else
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
								break;
							case 4:
								if (tokens[1] == "ADD_DATABASE")
								{
									connectDatabase(output, output_size, tokens[2], tokens[3]);
								}
								else if (tokens[1] == "ADD_PROTOCOL")
								{
									addProtocol(output, output_size, "", tokens[2], tokens[3], "");
								}
								else if (tokens[1] == "DATEADD")
								{
									std::string result;
									getDateAdd(tokens[2], tokens[3], result);
									safeCopyOutput(output, output_size, result);
								}
								else
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
								break;
							case 5:
								if (tokens[1] == "ADD_PROTOCOL")
								{
									addProtocol(output, output_size, "", tokens[2], tokens[3], tokens[4]);
								}
								else if (tokens[1] == "ADD_DATABASE_PROTOCOL")
								{
									addProtocol(output, output_size, tokens[2], tokens[3], tokens[4], "");
								}
								else
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
								break;
							case 6:
								if (tokens[1] == "ADD_DATABASE_PROTOCOL")
								{
									addProtocol(output, output_size, tokens[2], tokens[3], tokens[4], tokens[5]);
								}
								else
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
								break;
							default:
								{
									safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
									logger->error("extDB3: Error Invalid Format: {0}", input_str);
								}
						}
					}
					break;
				}
				default:
				{
					safeCopyOutput(output, output_size, "[0,\"Error Invalid Message\"]");
					logger->error("extDB3: Error Invalid Message: {0}", input_str);
				}
			}
		}
		#ifdef DEBUG_LOGGING
			logger->info("extDB3: Output to Server: {0}", output);
		#endif
	}
	catch (spdlog::spdlog_ex& e)
	{
		safeCopyOutput(output, output_size, "[0,\"Error LOGGER\"]");
		std::cout << "SPDLOG ERROR: " << e.what() << std::endl;
	}
	catch (const std::exception& e)
	{
		safeCopyOutput(output, output_size, "[0,\"Error Internal Exception\"]");
		if (logger)
		{
			logger->error("extDB3: Unhandled Exception: {0}", e.what());
		}
	}
	catch (...)
	{
		safeCopyOutput(output, output_size, "[0,\"Error Internal Exception\"]");
		if (logger)
		{
			logger->error("extDB3: Unknown Unhandled Exception");
		}
	}
}


int Ext::callExtensionArgs(char *output, const int &output_size, const char *function, const char **argv, int argc)
{
	try
	{
		std::string func(function ? function : "");
		if (argc < 0)
		{
			argc = 0;
		}

		// Legacy string command passthrough when called with empty args array
		if (argc == 0 && func.find(':') != std::string::npos)
		{
			callExtension(output, output_size, func.c_str());
			return outputToReturnCode(output);
		}

		std::vector<std::string> args;
		args.reserve(static_cast<std::size_t>(argc));
		for (int i = 0; i < argc; ++i)
		{
			args.push_back(unquoteArmaArg(argv ? argv[i] : nullptr));
		}

		std::string cmd = boost::algorithm::to_upper_copy(func);

		auto protocolExists = [this](const std::string &protocol_name) -> bool {
			std::lock_guard<std::mutex> lock(mutex_vec_protocols);
			return std::find_if(vec_protocols.begin(), vec_protocols.end(), [&](const protocol_struct& elem) { return protocol_name == elem.name; }) != vec_protocols.end();
		};

		// Utility commands available both locked and unlocked
		if (cmd == "VERSION")
		{
			safeCopyOutput(output, output_size, EXTDB_VERSION);
			return 0;
		}
		if (cmd == "BEGUID" || cmd == "GUID")
		{
			if (args.size() != 1)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			std::string result;
			getBeGuid(args[0], result);
			safeCopyOutput(output, output_size, result);
			return outputToReturnCode(output);
		}
		if (cmd == "LOCAL_TIME")
		{
			std::string result;
			if (args.empty())
			{
				getLocalTime(result);
			}
			else
			{
				std::string offset = args[0];
				getLocalTime(offset, result);
			}
			safeCopyOutput(output, output_size, result);
			return outputToReturnCode(output);
		}
		if (cmd == "UTC_TIME")
		{
			std::string result;
			if (args.empty())
			{
				getUTCTime(result);
			}
			else
			{
				std::string offset = args[0];
				getUTCTime(offset, result);
			}
			safeCopyOutput(output, output_size, result);
			return outputToReturnCode(output);
		}
		if (cmd == "UPTIME" || cmd == "UPTIME2")
		{
			if (args.size() != 1)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			std::string unit = boost::algorithm::to_upper_copy(args[0]);
			std::string result;
			if (cmd == "UPTIME")
			{
				getUPTime(unit, result);
			}
			else
			{
				getUPTime2(unit, result);
			}
			safeCopyOutput(output, output_size, result);
			return outputToReturnCode(output);
		}
		if (cmd == "DATEADD")
		{
			if (args.size() != 2)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			std::string t1 = args[0];
			std::string t2 = args[1];
			std::string result;
			getDateAdd(t1, t2, result);
			safeCopyOutput(output, output_size, result);
			return outputToReturnCode(output);
		}
		if (cmd == "LOCK_STATUS")
		{
			safeCopyOutput(output, output_size, ext_info.extDB_lock ? "[1]" : "[0]");
			return 0;
		}
		if (cmd == "CALLBACK_STATUS")
		{
			safeCopyOutput(output, output_size, hasCallback() ? "[1]" : "[0]");
			return 0;
		}
		if (cmd == "OUTPUTSIZE")
		{
			safeCopyOutput(output, output_size, std::to_string(output_size));
			return 0;
		}
		if (cmd == "UNLOCK")
		{
			if (!ext_info.extDB_lock)
			{
				safeCopyOutput(output, output_size, "[1]");
				return 0;
			}
			if (args.size() == 1 && !ext_info.extDB_lockCode.empty() && args[0] == ext_info.extDB_lockCode)
			{
				ext_info.extDB_lockCode.clear();
				ext_info.extDB_lock = false;
				logger->info("extDB3: UnLocked");
				safeCopyOutput(output, output_size, "[1]");
				return 0;
			}
			safeCopyOutput(output, output_size, "[0]");
			return 1;
		}

		// Protocol execution commands
		if (cmd == "SYNC" || cmd == "0")
		{
			if (args.size() < 2)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			std::vector<std::string> proto_args(args.begin() + 1, args.end());
			syncCallProtocolArgs(output, output_size, args[0], proto_args);
			return outputToReturnCode(output);
		}
		if (cmd == "ASYNC" || cmd == "1")
		{
			if (args.size() < 2)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			if (!protocolExists(args[0]))
			{
				safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
				return 1;
			}
			std::string proto_name = args[0];
			std::vector<std::string> proto_args(args.begin() + 1, args.end());
			io_service.post([this, proto_name = std::move(proto_name), proto_args = std::move(proto_args)]() mutable {
				onewayCallProtocolArgs(proto_name, std::move(proto_args));
			});
			safeCopyOutput(output, output_size, "[1]");
			return 0;
		}
		if (cmd == "ASYNC_SAVE" || cmd == "2")
		{
			if (args.size() < 2)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			if (!protocolExists(args[0]))
			{
				safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
				return 1;
			}
			unsigned long unique_id;
			{
				std::lock_guard<std::mutex> lock(mutex_results);
				unique_id = unique_id_counter++;
				stored_results[unique_id].wait = true;
			}
			std::string proto_name = args[0];
			std::vector<std::string> proto_args(args.begin() + 1, args.end());
			io_service.post([this, output_size, proto_name = std::move(proto_name), proto_args = std::move(proto_args), unique_id]() mutable {
				asyncCallProtocolArgs(output_size, proto_name, std::move(proto_args), unique_id);
			});
			safeCopyOutput(output, output_size, "[2,\"" + std::to_string(unique_id) + "\"]");
			return 0;
		}
		if (cmd == "ASYNC_CALLBACK" || cmd == "CALLBACK" || cmd == "3" || cmd == "ASYNC_CALLBACK_TAG" || cmd == "CALLBACK_TAG")
		{
			if (!hasCallback())
			{
				safeCopyOutput(output, output_size, "[0,\"Error Callback Not Registered\"]");
				logger->warn("extDB3: Async callback requested via RVExtensionArgs but no callback was registered");
				return 1;
			}
			const bool has_custom_tag = (cmd == "ASYNC_CALLBACK_TAG" || cmd == "CALLBACK_TAG");
			const std::size_t min_args = has_custom_tag ? 3 : 2;
			if (args.size() < min_args)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			std::string cb_tag = has_custom_tag ? args[0] : "extDB3_async";
			std::string proto_name = has_custom_tag ? args[1] : args[0];
			if (!protocolExists(proto_name))
			{
				safeCopyOutput(output, output_size, "[0,\"Error Unknown Protocol\"]");
				return 1;
			}
			unsigned long unique_id;
			{
				std::lock_guard<std::mutex> lock(mutex_results);
				unique_id = unique_id_counter++;
			}
			std::vector<std::string> proto_args(args.begin() + (has_custom_tag ? 2 : 1), args.end());
			io_service.post([this, output_size, proto_name = std::move(proto_name), proto_args = std::move(proto_args), unique_id, cb_tag = std::move(cb_tag)]() mutable {
				asyncCallbackProtocolArgs(output_size, proto_name, std::move(proto_args), unique_id, cb_tag);
			});
			safeCopyOutput(output, output_size, "[2,\"" + std::to_string(unique_id) + "\"]");
			return 0;
		}
		if (cmd == "GET" || cmd == "4")
		{
			if (args.size() != 1)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			const unsigned long unique_id = std::strtoul(args[0].c_str(), NULL, 10);
			getSinglePartResult_mutexlock(output, output_size, unique_id);
			return 0;
		}
		if (cmd == "GET_MULTI" || cmd == "5")
		{
			if (args.size() != 1)
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			const unsigned long unique_id = std::strtoul(args[0].c_str(), NULL, 10);
			getMultiPartResult_mutexlock(output, output_size, unique_id);
			return 0;
		}

		// Setup commands (require unlocked state)
		if (ext_info.extDB_lock)
		{
			safeCopyOutput(output, output_size, "[0,\"Error extDB3 Locked\"]");
			return 1;
		}
		if (cmd == "LOCK")
		{
			ext_info.extDB_lock = true;
			if (!args.empty())
			{
				ext_info.extDB_lockCode = args[0];
			}
			logger->info("extDB3: Locked");
			safeCopyOutput(output, output_size, "[1]");
			return 0;
		}
		if (cmd == "RESET")
		{
			if (ext_info.allow_reset)
			{
				reset();
				safeCopyOutput(output, output_size, "[1]");
				return 0;
			}
			safeCopyOutput(output, output_size, "[0]");
			return 1;
		}
		if (cmd == "ADD_DATABASE")
		{
			if (args.size() == 1)
			{
				connectDatabase(output, output_size, args[0], args[0]);
			}
			else if (args.size() == 2)
			{
				connectDatabase(output, output_size, args[0], args[1]);
			}
			else
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			return outputToReturnCode(output);
		}
		if (cmd == "ADD_PROTOCOL")
		{
			if (args.size() == 2)
			{
				addProtocol(output, output_size, "", args[0], args[1], "");
			}
			else if (args.size() == 3)
			{
				addProtocol(output, output_size, "", args[0], args[1], args[2]);
			}
			else
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			return outputToReturnCode(output);
		}
		if (cmd == "ADD_DATABASE_PROTOCOL")
		{
			if (args.size() == 3)
			{
				addProtocol(output, output_size, args[0], args[1], args[2], "");
			}
			else if (args.size() == 4)
			{
				addProtocol(output, output_size, args[0], args[1], args[2], args[3]);
			}
			else
			{
				safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
				return 1;
			}
			return outputToReturnCode(output);
		}

		safeCopyOutput(output, output_size, "[0,\"Error Invalid Format\"]");
		logger->error("extDB3: RVExtensionArgs Unknown Command: {0}", func);
		return 1;
	}
	catch (spdlog::spdlog_ex& e)
	{
		safeCopyOutput(output, output_size, "[0,\"Error LOGGER\"]");
		std::cout << "SPDLOG ERROR: " << e.what() << std::endl;
		return 1;
	}
	catch (const std::exception& e)
	{
		safeCopyOutput(output, output_size, "[0,\"Error Internal Exception\"]");
		if (logger)
		{
			logger->error("extDB3: Unhandled RVExtensionArgs Exception: {0}", e.what());
		}
		return 1;
	}
	catch (...)
	{
		safeCopyOutput(output, output_size, "[0,\"Error Internal Exception\"]");
		if (logger)
		{
			logger->error("extDB3: Unknown Unhandled RVExtensionArgs Exception");
		}
		return 1;
	}
}
