#include "pch.h"
#include "InstanceCreate.h"

#include <cstdint>
#include <cstdio>

using namespace Cheat::Features;

int l_Instance_new(lua_State* L)
{
	const char* name = luaL_checkstring(L, 1);
	if (!name || !name[0])
	{
		lua_pushnil(L);
		return 1;
	}

	std::uint64_t parent = 0;
	if (!lua_isnoneornil(L, 2))
	{
		auto* pud = static_cast<LuaInstance*>(luaL_testudata(L, 2, k_mt));
		if (!pud)
		{
			lua_pushnil(L);
			return 1;
		}
		parent = pud->address;
	}

	std::uint64_t addr = 0;
	if (!InstanceCreate::New(name, parent, &addr) || !addr)
	{
		char buf[128]{};
		const int fe = InstanceCreate::LastFail();
		const char* why = "";
		switch (fe)
		{
		case 3:  why = "unknown class"; break;
		case 6:  why = "no call gate"; break;
		case 8:  why = "gate timeout"; break;
		case 9:  why = "not creatable"; break;
		case 10: why = "create timeout"; break;
		case 11: why = "create returned junk"; break;
		case 12: why = "parent failed"; break;
		default: break;
		}

		if (why[0])
			std::snprintf(buf, sizeof(buf), "unable create %s: %s", name, why);
		else
			std::snprintf(buf, sizeof(buf), "unable create %s (%d)", name, fe);

		lua_getglobal(L, "print");
		if (lua_isfunction(L, -1))
		{
			lua_pushstring(L, buf);
			lua_pcall(L, 1, 0, 0);
		}
		else
			lua_pop(L, 1);

		lua_pushnil(L);
		return 1;
	}

	PushInstance(L, addr);
	return 1;
}

void RegisterInstanceNew(lua_State* L)
{
	lua_newtable(L);
	lua_pushcfunction(L, l_Instance_new);
	lua_setfield(L, -2, "new");
	lua_setglobal(L, "Instance");
}
