/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#include <string>

#include <boost/algorithm/string.hpp>

#include "ext.h"

#ifdef TEST_APP
	int main(int nNumberofArgs, char* pszArgs[])
	{
		(void)nNumberofArgs;
		(void)pszArgs;

		int result_size = 80;
		char result[81] = {0};
		std::string input_str;

		Ext *extension = new Ext(std::string(""));

		bool test = false;
		int test_counter = 0;
		for (;;)
		{
			result[0] = '\0';
			if (!std::getline(std::cin, input_str))
			{
				break;
			}
			if (boost::algorithm::iequals(input_str, "Quit") == 1)
			{
				break;
			}
			else if (boost::algorithm::iequals(input_str, "Test") == 1)
			{
				test = true;
			}
			else
			{
				extension->callExtension(result, result_size, input_str.c_str());
				extension->console->info("extDB3: {0}", result);
			}
			while (test)
			{
				if (test_counter >= 10000)
				{
					test_counter = 0;
					test = false;
					break;
				}
				++test_counter;
				extension->callExtension(result, result_size, "1:SQL:TEST1:testing");
				extension->callExtension(result, result_size, "1:SQL:TEST2:testing");
				extension->callExtension(result, result_size, "1:SQL:TEST3:testing");
				extension->callExtension(result, result_size, "1:SQL:TEST4:testing");
				extension->callExtension(result, result_size, "1:SQL:TEST5:testing");
				extension->console->info("extDB3: {0}", result);
			}
		}
		delete extension;
		return 0;
	}
#endif
