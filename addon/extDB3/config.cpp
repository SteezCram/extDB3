class CfgPatches
{
	class extDB3
	{
		projectName = "extDB3";
		author = "Torndeco";
		version = "1.037";
		requiredAddons[] = {};
		units[] = {};
	};
};

class CfgFunctions
{
	class extDB3
	{
		class system
		{
			file = "extDB3\system";
			class preInit { preInit = 1; };
		};

		class functions
		{
			file = "extDB3\functions";
			class isLoaded {};
			class version {};
			class parseResult {};
			class init {};
			class sync {};
			class async {};
			class asyncWait {};
			class asyncCallback {};
			class beGuid {};
			class time {};
			class dateAdd {};
			class uptime {};
			class strip {};
			class lock {};
			class reset {};
		};
	};
};
