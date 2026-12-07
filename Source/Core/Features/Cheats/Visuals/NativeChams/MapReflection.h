#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <d3d11.h>

namespace map_reflection
{

// Remote state layout offset (RTX archive). Requires NativeChams state page >= kStatePageSize.
constexpr std::uintptr_t kRemoteReflOffset = 0x1500;
constexpr std::uintptr_t kStatePageSize = 0x3000;
constexpr std::uint32_t kReflCbSlot = 12;
constexpr std::uint32_t kReflSrvSlot = 26;

#pragma pack(push, 8)
struct RemoteRefl
{
	std::uint32_t on;
	std::uint32_t frame_id;
	std::uint32_t copies;
	std::uint32_t gen[2];
	std::uint32_t reserved0;
	std::uint64_t now;
	std::uint64_t view;
	std::uint64_t src[2];
	std::uint64_t copy[2];
	std::uint64_t srv[2];
	std::uint64_t cb;
	std::uint64_t vp_src;
	std::uint64_t reserved1;
	float block[24];
	std::uint8_t desc[2][0x30];
	std::uint64_t saved_cb[2];
	std::uint64_t saved_srv[2];
	std::uint32_t bound;
	std::uint32_t saved_pad;
	std::uint64_t fn_bind;
	std::uint64_t fn_restore;
};
#pragma pack(pop)

static_assert(offsetof(RemoteRefl, fn_bind) == 0x158);
static_assert(offsetof(RemoteRefl, fn_restore) == 0x160);
static_assert(offsetof(RemoteRefl, block) == 0x70);

// ps_reflect reads cape_tint / cape_pad in the native chams constant buffer.
struct ReflectionUniforms
{
	float cape_tint[4]{};
	float cape_pad[4]{};
};

// Host compile of ps_reflect (CHAM_REFL_ONLY). Returns D3D bytecode for plain or MSAA copy path.
bool CompilePixelShader(bool multisample, std::vector<std::uint8_t>& bytecode, std::string* error = nullptr);

// Maps Globals::Visuals Map_* into shader-facing reflection uniforms.
void FillUniformsFromGlobals(ReflectionUniforms& out);

bool ColorCopyDesc(const ::D3D11_TEXTURE2D_DESC& src,
	::D3D11_TEXTURE2D_DESC& tex,
	::D3D11_SHADER_RESOURCE_VIEW_DESC& sv,
	bool& msaa);
bool DepthCopyDesc(const ::D3D11_TEXTURE2D_DESC& src,
	::D3D11_TEXTURE2D_DESC& tex,
	::D3D11_SHADER_RESOURCE_VIEW_DESC& sv,
	bool& msaa);

// User wants screen-space map reflection (Map Chams / reflect objects / strength).
bool Want();

const char* Status();

using MemWriteRaw = std::function<std::size_t(std::uintptr_t address, const void* data, std::size_t bytes)>;
using MemWriteU32 = std::function<bool(std::uintptr_t address, std::uint32_t value)>;
using MemWriteU64 = std::function<bool(std::uintptr_t address, std::uint64_t value)>;
using MemWriteF32 = std::function<bool(std::uintptr_t address, float value)>;

struct TickContext
{
	std::uintptr_t state = 0;
	bool hooked = false;
	bool depth_reverse = false;
	MemWriteRaw write_raw;
	MemWriteU32 write_u32;
	MemWriteU64 write_u64;
	MemWriteF32 write_f32;
	std::uintptr_t view_matrix_src = 0; // game view-projection for RemoteRefl::vp_src
};

// Compile shaders on host, mirror uniforms, toggle RemoteRefl::on when hooks exist.
void Tick(const TickContext& ctx);

// Bytecode for ps_reflect after successful host compile (plain build).
const std::vector<std::uint8_t>& PlainBytecode();

/*
 * Integration gaps (NativeChams draw thunk not yet extended):
 * - Sky-draw OMGetRenderTargets + CopyResource into RemoteRefl (archive NativeThunks §4)
 * - Map draw second pass with ps_reflect, bind_refl / restore_refl (§5–8)
 * - map_scan / RemoteWorld targeting workspace mesh ranges (§13–14)
 * - fn_bind / fn_restore code caves + map_ps selection (§9–11)
 * - Present stub room for capture may need a separate thunk buffer (4 KiB limit in archive)
 */
} // namespace map_reflection
