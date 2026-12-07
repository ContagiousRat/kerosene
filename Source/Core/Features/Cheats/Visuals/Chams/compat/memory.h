#pragma once

#include "Driver/Driver.h"

#include <cstdint>
#include <string>
#include <type_traits>

namespace sdk {
class c_instance;
}

// Thin gelato-compatible wrapper around our global Driver.
class memory_t final {
public:
	template <typename T>
	T read(std::uint64_t address)
	{
		if constexpr (std::is_base_of_v<sdk::c_instance, T>)
		{
			std::uint64_t handle = 0;
			if (Driver)
				Driver->ReadRaw(address, &handle, sizeof(handle));
			return T(handle);
		}
		else
		{
			if (!Driver)
				return T{};
			return Driver->Read<T>(address);
		}
	}

	template <typename T>
	void write(std::uint64_t address, T value)
	{
		if (Driver)
			Driver->Write<T>(address, value);
	}

	std::string read_string(std::uint64_t address)
	{
		if (!Driver)
			return {};
		return Driver->Read_String(address);
	}

	bool read_raw(std::uint64_t address, void* buffer, std::uint32_t size)
	{
		if (!Driver || !buffer || size == 0)
			return false;
		return Driver->ReadRaw(address, buffer, size) == size;
	}

	bool write_raw(std::uint64_t address, const void* buffer, std::uint32_t size)
	{
		if (!Driver || !buffer || size == 0)
			return false;
		return Driver->WriteRaw(address, buffer, size) == size;
	}

	std::uint64_t get_module_address()
	{
		return Driver ? Driver->Get_Module() : 0;
	}

	HANDLE get_process_handle()
	{
		return Driver ? Driver->Get_Handle() : nullptr;
	}
};

inline memory_t memory_object{};
inline memory_t* memory = &memory_object;
