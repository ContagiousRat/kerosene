#pragma once
/* =============================================================
/*                       jewsploit offsets
/*              https://discord.gg/GDGMtKcARQ
/* -------------------------------------------------------------
/*  Roblox Version  : version-a6be0dc9d0dd480e
/*  Custom dump     : python tools/live_dump/custom_dump.py
/* =============================================================
*/

#include <cstdint>
#include <string>

namespace Offsets {
    inline std::string ClientVersion = "version-a6be0dc9d0dd480e";

    namespace AirProperties {
         static constexpr uintptr_t AirDensity = 0x18;
         static constexpr uintptr_t GlobalWind = 0x3c;
    }

    namespace Alloc {
         // version-4ea8e85481e34f46 (match Engine/Offsets + glock)
         static constexpr uintptr_t Free = 0x0;
         static constexpr uintptr_t Malloc = 0x799600;
    }

    namespace AnimationTrack {
         static constexpr uintptr_t Animation = 0xa0;
         static constexpr uintptr_t Animator = 0xf8;
         static constexpr uintptr_t IsPlaying = 0xcc;
         static constexpr uintptr_t Looped = 0xcd;
         static constexpr uintptr_t Speed = 0xbc;
         static constexpr uintptr_t TimePosition = 0xc0;
    }

    namespace Animator {
         static constexpr uintptr_t ActiveAnimations = 0x920;
    }

    namespace Atmosphere {
         static constexpr uintptr_t Color = 0xa0;
         static constexpr uintptr_t Decay = 0xac;
         static constexpr uintptr_t Density = 0xb8;
         static constexpr uintptr_t Glare = 0xbc;
         static constexpr uintptr_t Haze = 0xc0;
         static constexpr uintptr_t Offset = 0xc4;
    }

    namespace Attachment {
         static constexpr uintptr_t Position = 0xac;
    }

    namespace Attribute {
         static constexpr uintptr_t Key = 0x0;
         static constexpr uintptr_t Size = 0x58;
         static constexpr uintptr_t TypeIdRva = 0x7e41a2c;
         static constexpr uintptr_t Value = 0x18;
    }

    namespace AttributesMap {
         static constexpr uintptr_t Attributes = 0x8;
         static constexpr uintptr_t Length = 0x10;
    }

    namespace BasePart {
         static constexpr uintptr_t CastShadow = 0x120;
         static constexpr uintptr_t Color3 = 0x11c;
         static constexpr uintptr_t Locked = 0x121;
         static constexpr uintptr_t Massless = 0x122;
         static constexpr uintptr_t Primitive = 0x178;
         static constexpr uintptr_t Reflectance = 0xf4;
         static constexpr uintptr_t Shape = 0x1c0;
         static constexpr uintptr_t Transparency = 0x118;
    }

    namespace Beam {
         static constexpr uintptr_t Attachment0 = 0x148;
         static constexpr uintptr_t Attachment1 = 0x158;
         static constexpr uintptr_t Brightness = 0x168;
         static constexpr uintptr_t CurveSize0 = 0x16c;
         static constexpr uintptr_t CurveSize1 = 0x170;
         static constexpr uintptr_t LightEmission = 0x174;
         static constexpr uintptr_t LightInfluence = 0x178;
         static constexpr uintptr_t Texture = 0x128;
         static constexpr uintptr_t TextureLength = 0x184;
         static constexpr uintptr_t TextureSpeed = 0x18c;
         static constexpr uintptr_t Width0 = 0x190;
         static constexpr uintptr_t Width1 = 0x194;
         static constexpr uintptr_t ZOffset = 0x198;
    }

    namespace BloomEffect {
         static constexpr uintptr_t Enabled = 0x98;
         static constexpr uintptr_t Intensity = 0xa0;
         static constexpr uintptr_t Size = 0xa4;
         static constexpr uintptr_t Threshold = 0xa8;
    }

    namespace BlurEffect {
         static constexpr uintptr_t Enabled = 0x98;
         static constexpr uintptr_t Size = 0xa0;
    }

    namespace ByteCode {
         static constexpr uintptr_t Pointer = 0x18;
         static constexpr uintptr_t Size = 0x28;
    }

    namespace Camera {
         static constexpr uintptr_t CameraSubject = 0xb0;
         static constexpr uintptr_t CameraType = 0x120;
         static constexpr uintptr_t FieldOfView = 0x128;
         static constexpr uintptr_t ImagePlaneDepth = 0x2d4;
         static constexpr uintptr_t Position = 0xe4;
         static constexpr uintptr_t Rotation = 0xc0;
         static constexpr uintptr_t Viewport = 0x284;
         static constexpr uintptr_t ViewportSize = 0x2c4;
    }

    namespace CharacterMesh {
         static constexpr uintptr_t BaseTextureId = 0xb0;
         static constexpr uintptr_t BodyPart = 0x130;
         static constexpr uintptr_t MeshId = 0xe0;
         static constexpr uintptr_t OverlayTextureId = 0x110;
    }

    namespace Chat {
         static constexpr uintptr_t IsFocused = 0x154;
    }

    namespace ClickDetector {
         static constexpr uintptr_t MaxActivationDistance = 0xd0;
         static constexpr uintptr_t MouseIcon = 0xb0;
    }

    namespace Clothing {
         static constexpr uintptr_t Color3 = 0x108;
         static constexpr uintptr_t Template = 0xe8;
    }

    namespace ColorCorrectionEffect {
         static constexpr uintptr_t Brightness = 0xdc;
         static constexpr uintptr_t Contrast = 0xe4;
         static constexpr uintptr_t Enabled = 0x98;
         static constexpr uintptr_t TintColor = 0xd0;
    }

    namespace ColorGradingEffect {
         static constexpr uintptr_t Enabled = 0x98;
         static constexpr uintptr_t TonemapperPreset = 0xa0;
    }

    namespace DataModel {
         static constexpr uintptr_t CreatorId = 0x190;
         static constexpr uintptr_t GameId = 0x198;
         static constexpr uintptr_t GameLoaded = 0x5b8;
         static constexpr uintptr_t JobId = 0x108;
         static constexpr uintptr_t PlaceId = 0x1a0;
         static constexpr uintptr_t PlaceVersion = 0x1bc;
         static constexpr uintptr_t PrimitiveCount = 0x430;
         static constexpr uintptr_t ScriptContext = 0x440;
         static constexpr uintptr_t ServerIP = 0x5a0;
         static constexpr uintptr_t ToRenderView1 = 0x1d8;
         static constexpr uintptr_t ToRenderView2 = 0x8;
         static constexpr uintptr_t ToRenderView3 = 0x28;
         static constexpr uintptr_t Workspace = 0x168;
    }

    namespace DepthOfFieldEffect {
         static constexpr uintptr_t Enabled = 0x98;
         static constexpr uintptr_t FarIntensity = 0xa0;
         static constexpr uintptr_t FocusDistance = 0xa4;
         static constexpr uintptr_t InFocusRadius = 0xa8;
         static constexpr uintptr_t NearIntensity = 0xac;
    }

    namespace DragDetector {
         static constexpr uintptr_t ActivatedCursorIcon = 0x188;
         static constexpr uintptr_t CursorIcon = 0xb0;
         static constexpr uintptr_t MaxActivationDistance = 0xd0;
         static constexpr uintptr_t MaxDragAngle = 0x270;
         static constexpr uintptr_t MaxDragTranslation = 0x234;
         static constexpr uintptr_t MaxForce = 0x274;
         static constexpr uintptr_t MaxTorque = 0x278;
         static constexpr uintptr_t MinDragAngle = 0x27c;
         static constexpr uintptr_t MinDragTranslation = 0x240;
         static constexpr uintptr_t ReferenceInstance = 0x1b8;
         static constexpr uintptr_t Responsiveness = 0x288;
    }

    namespace FakeDataModel {
         static constexpr uintptr_t Pointer = 0x8f64f10;
         static constexpr uintptr_t RealDataModel = 0x1f8;
    }

    namespace FastClusterEntity {
         static constexpr uintptr_t AlphaByte = 0x14;
         static constexpr uintptr_t BBoxMaxX = 0xA4;
         static constexpr uintptr_t BBoxMaxY = 0xA8;
         static constexpr uintptr_t BBoxMaxZ = 0xAC;
         static constexpr uintptr_t BBoxMinX = 0x98;
         static constexpr uintptr_t BBoxMinY = 0x9C;
         static constexpr uintptr_t BBoxMinZ = 0xA0;
         static constexpr uintptr_t ContextPtr = 0x8;
         static constexpr uintptr_t DecalMaterialPtr = 0x48;
         static constexpr uintptr_t MaterialPtr = 0x20;
         static constexpr uintptr_t PrimitiveIndexArrayPtr = 0x80;
         static constexpr uintptr_t RenderQueueId = 0x10;
         static constexpr uintptr_t TechniqueArrayPtr = 0x70;
         static constexpr uintptr_t VTableRva = 0x70b42e0;

         namespace Context {
              static constexpr uintptr_t PrimitivePoolPtr = 0x1A0;
         }

         namespace PrimitivePool {
              static constexpr uintptr_t ArrayBase = 0x20;
         }

         namespace PrimitiveRecord {
              static constexpr uintptr_t Stride = 48;
              static constexpr uintptr_t Translation = 36;
         }
    }

    namespace GuiBase2D {
         static constexpr uintptr_t AbsolutePosition = 0xf4;
         static constexpr uintptr_t AbsoluteRotation = 0xd0;
         static constexpr uintptr_t AbsoluteSize = 0xfc;
    }

    namespace GuiObject {
         static constexpr uintptr_t BackgroundColor3 = 0x2d8;
         static constexpr uintptr_t BackgroundTransparency = 0x2fc;
         static constexpr uintptr_t BorderColor3 = 0x2e4;
         static constexpr uintptr_t Image = 0x670;
         static constexpr uintptr_t LayoutOrder = 0x314;
         static constexpr uintptr_t Position = 0x2a8;
         static constexpr uintptr_t RichText = 0x7c8;
         static constexpr uintptr_t Rotation = 0x32c;
         static constexpr uintptr_t ScreenGui_Enabled = 0x40d;
         static constexpr uintptr_t Size = 0x2c8;
         static constexpr uintptr_t Text = 0xa30;
         static constexpr uintptr_t TextColor3 = 0xae0;
         static constexpr uintptr_t Visible = 0x72d;
         static constexpr uintptr_t ZIndex = 0x33c;
    }

    namespace Humanoid {
         static constexpr uintptr_t AutoJumpEnabled = 0x1cc;
         static constexpr uintptr_t AutomaticScalingEnabled = 0x1ce;
         static constexpr uintptr_t AutoRotate = 0x1cd;
         static constexpr uintptr_t BreakJointsOnDeath = 0x1d0;
         static constexpr uintptr_t CameraOffset = 0x110;
         static constexpr uintptr_t DisplayDistanceType = 0x174;
         static constexpr uintptr_t DisplayName = 0xa0;
         static constexpr uintptr_t EvaluateStateMachine = 0x1d1;
         static constexpr uintptr_t FloorMaterial = 0x178;
         static constexpr uintptr_t Health = 0x184;
         static constexpr uintptr_t HealthDisplayDistance = 0x17c;
         static constexpr uintptr_t HealthDisplayType = 0x180;
         static constexpr uintptr_t HipHeight = 0x188;
         static constexpr uintptr_t HumanoidRootPart = 0x460;
         static constexpr uintptr_t HumanoidState = 0x8a8;
         static constexpr uintptr_t HumanoidStateID = 0x20;
         static constexpr uintptr_t IsWalking = 0xa3e;
         static constexpr uintptr_t Jump = 0x1d4;
         static constexpr uintptr_t JumpHeight = 0x198;
         static constexpr uintptr_t JumpPower = 0x19c;
         static constexpr uintptr_t MaxHealth = 0x1a0;
         static constexpr uintptr_t MaxSlopeAngle = 0x1a4;
         static constexpr uintptr_t MoveDirection = 0x134;
         static constexpr uintptr_t MoveToPart = 0x100;
         static constexpr uintptr_t MoveToPoint = 0x158;
         static constexpr uintptr_t NameDisplayDistance = 0x1a8;
         static constexpr uintptr_t NameOcclusion = 0x1ac;
         static constexpr uintptr_t PlatformStand = 0x1d5;
         static constexpr uintptr_t PlatformStatePointer = 0xc27fa5de;
         static constexpr uintptr_t RequiresNeck = 0x1d6;
         static constexpr uintptr_t RigType = 0x1b8;
         static constexpr uintptr_t SeatPart = 0xf0;
         static constexpr uintptr_t Sit = 0x1d7;
         static constexpr uintptr_t TargetPoint = 0x140;
         static constexpr uintptr_t UseJumpPower = 0x1d9;
         static constexpr uintptr_t Walkspeed = 0x1c8;
         static constexpr uintptr_t WalkspeedCheck = 0x39c;
         static constexpr uintptr_t WalkTimer = 0x3e8;
    }

    namespace Instance {
         static constexpr uintptr_t AttributeContainer = 0x48;
         static constexpr uintptr_t AttributeList = 0x18;
         static constexpr uintptr_t AttributeToNext = 0x58;
         static constexpr uintptr_t AttributeToValue = 0x18;
         static constexpr uintptr_t ChildrenEnd = 0x8;
         static constexpr uintptr_t ChildrenStart = 0x70;
         static constexpr uintptr_t ClassBase = 0x1b8;
         static constexpr uintptr_t ClassByName = 0x507a230;
         static constexpr uintptr_t ClassDescriptor = 0x18;
         static constexpr uintptr_t ClassName = 0x8;
         static constexpr uintptr_t ComponentMap = 0x38;
         static constexpr uintptr_t Creator_create = 0x0;
         static constexpr uintptr_t Creator_isCreatable = 0x10;
         static constexpr uintptr_t CreatorFromClass = 0x4c32e60;
         static constexpr uintptr_t FromExisting = 0x1e013c0;
         static constexpr uintptr_t Name = 0x0;
         static constexpr uintptr_t New = 0x1e00d00;
         static constexpr uintptr_t Parent = 0x60;
         static constexpr uintptr_t PushToLua = 0x1d48ca0;
         // version-4ea8e85481e34f46 (match Engine/Offsets + glock)
         static constexpr uintptr_t SetParent = 0x1d54cc0;
         static constexpr uintptr_t This = 0x8;
         static constexpr uintptr_t WhJobNopSlot = 0x10;
         static constexpr uintptr_t WhJobVftable = 0x60424d8;
    }

    namespace Lighting {
         static constexpr uintptr_t Ambient = 0xb8;
         static constexpr uintptr_t Brightness = 0x100;
         static constexpr uintptr_t ClockTime = 0xb0;
         static constexpr uintptr_t ColorShift_Bottom = 0xc4;
         static constexpr uintptr_t ColorShift_Top = 0xd0;
         static constexpr uintptr_t EnvironmentDiffuseScale = 0x104;
         static constexpr uintptr_t EnvironmentSpecularScale = 0x108;
         static constexpr uintptr_t ExposureCompensation = 0x10c;
         static constexpr uintptr_t FogColor = 0xdc;
         static constexpr uintptr_t FogEnd = 0x114;
         static constexpr uintptr_t FogStart = 0x118;
         static constexpr uintptr_t GeographicLatitude = 0x11c;
         static constexpr uintptr_t GlobalShadows = 0x132;
         static constexpr uintptr_t GradientBottom = 0x180;
         static constexpr uintptr_t GradientTop = 0x140;
         static constexpr uintptr_t LightColor = 0x14c;
         static constexpr uintptr_t LightDirection = 0x158;
         static constexpr uintptr_t MoonPosition = 0x174;
         static constexpr uintptr_t OutdoorAmbient = 0xe8;
         static constexpr uintptr_t Sky = 0x1b8;
         static constexpr uintptr_t Source = 0x164;
         static constexpr uintptr_t SunPosition = 0x168;
    }

    namespace LocalScript {
         static constexpr uintptr_t ByteCode = 0x178;
         static constexpr uintptr_t GUID = 0xb8;
         static constexpr uintptr_t Hash = 0x188;
    }

    namespace LuaState {
         static constexpr uintptr_t Base = 0x78;
         static constexpr uintptr_t Global = 0x68;
         static constexpr uintptr_t Top = 0x80;
         static constexpr uintptr_t TypeTag = 0x0;
    }

    namespace Luau {
         static constexpr uintptr_t collectgarbage_wrap = 0x1e76340;
         static constexpr uintptr_t loadstring = 0x1e76ad0;
         static constexpr uintptr_t lua_gc = 0x4b61f60;
         static constexpr uintptr_t lua_getfield = 0x4b622b0;
         static constexpr uintptr_t lua_getglobal = 0x0;
         static constexpr uintptr_t lua_getmetatable = 0x4b623c0;
         static constexpr uintptr_t lua_gettop = 0x4b625f0;
         static constexpr uintptr_t lua_pcall = 0x4b69c60;
         static constexpr uintptr_t lua_pushboolean = 0x4b62fb0;
         static constexpr uintptr_t lua_pushlstring = 0x4b63370;
         static constexpr uintptr_t lua_pushnil = 0x4b63430;
         static constexpr uintptr_t lua_pushnumber = 0x4b63490;
         static constexpr uintptr_t lua_pushstring = 0x4b63510;
         static constexpr uintptr_t lua_pushvalue = 0x4b63740;
         static constexpr uintptr_t lua_rawget = 0x4b63a40;
         static constexpr uintptr_t lua_rawgetfield = 0x4b63ae0;
         static constexpr uintptr_t lua_rawset = 0x4b63f90;
         static constexpr uintptr_t lua_setfield = 0x4b64870;
         static constexpr uintptr_t lua_settop = 0x4b64bc0;
         static constexpr uintptr_t lua_tolstring = 0x4b64ff0;
         static constexpr uintptr_t luaC_fullgc = 0x4b6cb50;
         static constexpr uintptr_t luaC_step = 0x4b6cd20;
         static constexpr uintptr_t luaC_step_work = 0x4b6c800;
         static constexpr uintptr_t luaL_getmetafield = 0x4b69650;
         static constexpr uintptr_t pcall_wrap = 0x4b7e4b0;
         static constexpr uintptr_t print_wrap = 0x1e771f0;
         static constexpr uintptr_t require = 0x1e772e0;
         static constexpr uintptr_t require_impl = 0x0;
    }

    namespace LuauGlobal {
         static constexpr uintptr_t currentwhite = 0x10;
         static constexpr uintptr_t dummynode = 0x6bc02c8;
         static constexpr uintptr_t gcopages = 0x320;
         static constexpr uintptr_t gcopages_end = 0x0;
         static constexpr uintptr_t gcopages_large = 0x320;
         static constexpr uintptr_t gcopages_sizeclass = 0x1a8;
         static constexpr uintptr_t gcpause = 0x28;
         static constexpr uintptr_t gcstate = 0x11;
         static constexpr uintptr_t gcstepmul = 0x2c;
         static constexpr uintptr_t gcstepsize = 0x30;
         static constexpr uintptr_t GCthreshold = 0x50;
         static constexpr uintptr_t gray = 0x48;
         static constexpr uintptr_t grayagain = 0x40;
         static constexpr uintptr_t page_next_all = 0x8;
         static constexpr uintptr_t page_next_free = 0x18;
         static constexpr uintptr_t strt_hash = 0x10;
         static constexpr uintptr_t strt_size = 0x1c;
         static constexpr uintptr_t totalbytes = 0x58;
         static constexpr uintptr_t weak = 0x38;
    }

    namespace MaterialColors {
         static constexpr uintptr_t Asphalt = 0x30;
         static constexpr uintptr_t Basalt = 0x27;
         static constexpr uintptr_t Brick = 0xf;
         static constexpr uintptr_t Cobblestone = 0x33;
         static constexpr uintptr_t Concrete = 0xc;
         static constexpr uintptr_t CrackedLava = 0x2d;
         static constexpr uintptr_t Glacier = 0x1b;
         static constexpr uintptr_t Grass = 0x6;
         static constexpr uintptr_t Ground = 0x2a;
         static constexpr uintptr_t Ice = 0x36;
         static constexpr uintptr_t LeafyGrass = 0x39;
         static constexpr uintptr_t Limestone = 0x3f;
         static constexpr uintptr_t Mud = 0x24;
         static constexpr uintptr_t Pavement = 0x42;
         static constexpr uintptr_t Rock = 0x18;
         static constexpr uintptr_t Salt = 0x3c;
         static constexpr uintptr_t Sand = 0x12;
         static constexpr uintptr_t Sandstone = 0x21;
         static constexpr uintptr_t Slate = 0x9;
         static constexpr uintptr_t Snow = 0x1e;
         static constexpr uintptr_t WoodPlanks = 0x15;
    }

    namespace MaterialLayer {
         static constexpr uintptr_t ColorData = 0x24;
         static constexpr uintptr_t FillModeByte = 0x11;
         static constexpr uintptr_t Flags2 = 0x20;
         static constexpr uintptr_t MatFlags = 0x18;
         static constexpr uintptr_t Param = 0x1C;
         static constexpr uintptr_t Stride = 0x88;
    }

    namespace MeshContentProvider {
         static constexpr uintptr_t AssetID = 0x10;
         static constexpr uintptr_t Cache = 0xd8;
         static constexpr uintptr_t LRUCache = 0x20;
         static constexpr uintptr_t MeshData = 0x40;
         static constexpr uintptr_t ToMeshData = 0x40;
    }

    namespace MeshData {
         static constexpr uintptr_t FaceEnd = 0x38;
         static constexpr uintptr_t FaceStart = 0x30;
         static constexpr uintptr_t VertexEnd = 0x8;
         static constexpr uintptr_t VertexStart = 0x0;
    }

    namespace MeshPart {
         static constexpr uintptr_t MeshId = 0x310;
         static constexpr uintptr_t Texture = 0x340;
    }

    namespace Highlight {
         static constexpr uintptr_t FillColor = 0xc0;
         static constexpr uintptr_t FillTransparency = 0xcc;
         static constexpr uintptr_t OutlineTransparency = 0xd4;
         static constexpr uintptr_t Adornee = 0xd8;
         static constexpr uintptr_t OutlineColor = 0xe4;
         static constexpr uintptr_t Enabled = 0xf0;
         static constexpr uintptr_t DepthMode = 0xf4;
         static constexpr uintptr_t LineThickness = 0xf8;
         static constexpr uintptr_t Prop = 0x0;
         static constexpr uintptr_t SetEnabled = 0x0;
    }

    namespace Misc {
         static constexpr uintptr_t Adornee = 0xd8;
         static constexpr uintptr_t AnimationId = 0xa8;
         static constexpr uintptr_t StringLength = 0x10;
         static constexpr uintptr_t Value = 0xa0;
    }

    namespace Model {
         static constexpr uintptr_t PrimaryPart = 0x248;
         static constexpr uintptr_t Scale = 0x134;
    }

    namespace ModuleScript {
         static constexpr uintptr_t ByteCode = 0x120;
         static constexpr uintptr_t GUID = 0xb8;
         static constexpr uintptr_t Hash = 0x0;
         static constexpr uintptr_t IsCoreScript = 0x130;
    }

    namespace MouseService {
         static constexpr uintptr_t InputObject = 0xe8;
         static constexpr uintptr_t InputObject2 = 0xf8;
         static constexpr uintptr_t MousePosition = 0xbc;
         static constexpr uintptr_t SensitivityPointer = 0x0;
    }

    namespace ParticleEmitter {
         static constexpr uintptr_t Acceleration = 0x4e8;
         static constexpr uintptr_t Brightness = 0x544;
         static constexpr uintptr_t Drag = 0x548;
         static constexpr uintptr_t Lifetime = 0x50c;
         static constexpr uintptr_t LightEmission = 0x560;
         static constexpr uintptr_t LightInfluence = 0x564;
         static constexpr uintptr_t Rate = 0x570;
         static constexpr uintptr_t Rotation = 0x51c;
         static constexpr uintptr_t RotSpeed = 0x514;
         static constexpr uintptr_t Speed = 0x524;
         static constexpr uintptr_t SpreadAngle = 0x52c;
         static constexpr uintptr_t Texture = 0x498;
         static constexpr uintptr_t TimeScale = 0x584;
         static constexpr uintptr_t VelocityInheritance = 0x588;
         static constexpr uintptr_t ZOffset = 0x58c;
    }

    namespace Player {
         static constexpr uintptr_t AccountAge = 0x384;
         static constexpr uintptr_t CameraMode = 0x398;
         static constexpr uintptr_t DisplayName = 0x120;
         static constexpr uintptr_t HealthDisplayDistance = 0x3c0;
         static constexpr uintptr_t LocaleId = 0x100;
         static constexpr uintptr_t LocalPlayer = 0x118;
         static constexpr uintptr_t MaxZoomDistance = 0x390;
         static constexpr uintptr_t MinZoomDistance = 0x394;
         static constexpr uintptr_t ModelInstance = 0x2c0;
         static constexpr uintptr_t Mouse = 0x1330;
         static constexpr uintptr_t NameDisplayDistance = 0x3d0;
         static constexpr uintptr_t Team = 0x300;
         static constexpr uintptr_t TeamColor = 0x3d8;
         static constexpr uintptr_t UserId = 0xb8;
    }

    namespace PlayerConfigurer {
         static constexpr uintptr_t Pointer = 0x8cdead8;
    }

    namespace PlayerMouse {
         static constexpr uintptr_t Icon = 0xb0;
         static constexpr uintptr_t Workspace = 0x138;
    }

    namespace Primitive {
         static constexpr uintptr_t AssemblyAngularVelocity = 0xec;
         static constexpr uintptr_t AssemblyLinearVelocity = 0xe0;
         static constexpr uintptr_t Flags = 0x1be;
         static constexpr uintptr_t Material = 0x256;
         static constexpr uintptr_t Owner = 0x220;
         static constexpr uintptr_t Position = 0xd4;
         static constexpr uintptr_t Properties = 0xa0;
         static constexpr uintptr_t PropertyPosition = 0x90;
         static constexpr uintptr_t Rotation = 0xb0;
         static constexpr uintptr_t Size = 0x1c4;
         static constexpr uintptr_t Validate = 0x6;
    }

    namespace PrimitiveFlags {
         static constexpr uintptr_t Anchored = 0x2;
         static constexpr uintptr_t CanCollide = 0x8;
         static constexpr uintptr_t CanQuery = 0x20;
         static constexpr uintptr_t CanTouch = 0x10;
    }

    namespace ProximityPrompt {
         static constexpr uintptr_t ActionText = 0x98;
         static constexpr uintptr_t Enabled = 0x11e;
         static constexpr uintptr_t GamepadKeyCode = 0x104;
         static constexpr uintptr_t HoldDuration = 0x108;
         static constexpr uintptr_t KeyCode = 0x10c;
         static constexpr uintptr_t MaxActivationDistance = 0x110;
         static constexpr uintptr_t ObjectText = 0xb8;
         static constexpr uintptr_t RequiresLineOfSight = 0x11f;
    }

    namespace Reflection {
         static constexpr uintptr_t ClassDescCreatable = 0x10;
         static constexpr uintptr_t ClassDescFlags = 0x1bc;
         static constexpr uintptr_t CreatorTable = 0x8392d10;
         static constexpr uintptr_t EntryValue = 0x8;
         static constexpr uintptr_t NameRegistry = 0x85c7398;
         static constexpr uintptr_t NameTable = 0x50;
         static constexpr uintptr_t TableEmpty = 0x20;
         static constexpr uintptr_t TableEnd = 0x8;
         static constexpr uintptr_t TableStart = 0x0;
         static constexpr uintptr_t TableStride = 0x10;
    }

    namespace RenderJob {
         static constexpr uintptr_t FakeDataModel = 0x38;
         static constexpr uintptr_t RealDataModel = 0x1f0;
         static constexpr uintptr_t RenderView = 0x1e0;
    }

    namespace RenderQueue {
         static constexpr std::uint32_t AlwaysOnTop = 13u;
         static constexpr std::uint32_t AlwaysOnTopAdorns = 14u;
         static constexpr std::uint32_t Decals = 2u;
         static constexpr std::uint32_t Glass = 8u;
         static constexpr std::uint32_t GlassTint = 7u;
         static constexpr std::uint32_t OnTopReadOnlyDepth = 12u;
         static constexpr std::uint32_t OnTopWithDepth = 11u;
         static constexpr std::uint32_t Opaque = 0u;
         static constexpr std::uint32_t OpaqueAdorns = 4u;
         static constexpr std::uint32_t OpaqueCasters = 3u;
         static constexpr std::uint32_t OpaqueWithAlpha = 5u;
         static constexpr std::uint32_t Screen = 15u;
         static constexpr std::uint32_t ScreenOnTopOfBlur = 16u;
         static constexpr std::uint32_t Terrain = 1u;
         static constexpr std::uint32_t Transparent = 9u;
         static constexpr std::uint32_t TransparentCasters = 10u;
         static constexpr std::uint32_t Water = 6u;
    }

    namespace RenderView {
         static constexpr uintptr_t DeviceD3D11 = 0x10;
         static constexpr uintptr_t LightingValid = 0x0;
         static constexpr uintptr_t SkyValid = 0x0;
         static constexpr uintptr_t VisualEngine = 0x20;
    }

    namespace RunService {
         static constexpr uintptr_t HeartbeatFPS = 0xdc;
         static constexpr uintptr_t HeartbeatTask = 0x1f8;
    }

    namespace Script {
         static constexpr uintptr_t ByteCode = 0x178;
         static constexpr uintptr_t GUID = 0xb8;
         static constexpr uintptr_t Hash = 0x188;
    }

    namespace ScriptContext {
         static constexpr uintptr_t LuaState = 0x28;
         static constexpr uintptr_t LuaState2 = 0x28;
         static constexpr uintptr_t LuaStateAlt = 0xe8;
         static constexpr uintptr_t RequireBypass = 0xbc4;
         static constexpr uintptr_t VmEncryptedLuaState = 0xd0;
         static constexpr uintptr_t VmWrapper = 0x220;
         static constexpr uintptr_t VmWrapper2 = 0x528;
         static constexpr uintptr_t VmWrapperBig = 0x440;
    }

    namespace Seat {
         static constexpr uintptr_t Occupant = 0x200;
    }

    namespace Sky {
         static constexpr uintptr_t MoonAngularSize = 0x22c;
         static constexpr uintptr_t MoonTextureId = 0xb0;
         static constexpr uintptr_t SkyboxBk = 0xe0;
         static constexpr uintptr_t SkyboxDn = 0x110;
         static constexpr uintptr_t SkyboxFt = 0x140;
         static constexpr uintptr_t SkyboxLf = 0x170;
         static constexpr uintptr_t SkyboxOrientation = 0x220;
         static constexpr uintptr_t SkyboxRt = 0x1a0;
         static constexpr uintptr_t SkyboxUp = 0x1d0;
         static constexpr uintptr_t StarCount = 0x230;
         static constexpr uintptr_t SunAngularSize = 0x224;
         static constexpr uintptr_t SunTextureId = 0x200;
    }

    namespace Sound {
         static constexpr uintptr_t IsPlaying = 0x118;
         static constexpr uintptr_t Looped = 0x115;
         static constexpr uintptr_t PlaybackSpeed = 0xfc;
         static constexpr uintptr_t RollOffMaxDistance = 0x100;
         static constexpr uintptr_t RollOffMinDistance = 0x104;
         static constexpr uintptr_t SoundGroup = 0xd0;
         static constexpr uintptr_t SoundId = 0xb0;
         static constexpr uintptr_t Volume = 0x110;
    }

    namespace SpawnLocation {
         static constexpr uintptr_t AllowTeamChangeOnTouch = 0x1d8;
         static constexpr uintptr_t Enabled = 0x1d9;
         static constexpr uintptr_t ForcefieldDuration = 0x1d0;
         static constexpr uintptr_t Neutral = 0x1da;
         static constexpr uintptr_t TeamColor = 0x1d4;
    }

    namespace SpecialMesh {
         static constexpr uintptr_t MeshId = 0xe0;
         static constexpr uintptr_t Offset = 0xa0;
         static constexpr uintptr_t Scale = 0xac;
    }

    namespace StatsItem {
         static constexpr uintptr_t Value = 0x98;
    }

    namespace SunRaysEffect {
         static constexpr uintptr_t Enabled = 0x98;
         static constexpr uintptr_t Intensity = 0xa0;
         static constexpr uintptr_t Spread = 0xa4;
    }

    namespace SurfaceAppearance {
         static constexpr uintptr_t AlphaMode = 0x1d8;
         static constexpr uintptr_t Color = 0x1c0;
         static constexpr uintptr_t ColorMap = 0xb0;
         static constexpr uintptr_t EmissiveMaskContent = 0xe0;
         static constexpr uintptr_t EmissiveStrength = 0x1dc;
         static constexpr uintptr_t EmissiveTint = 0x1cc;
         static constexpr uintptr_t MetalnessMap = 0x110;
         static constexpr uintptr_t NormalMap = 0x140;
         static constexpr uintptr_t RoughnessMap = 0x170;
    }

    namespace TaskScheduler {
         static constexpr uintptr_t JobEnd = 0xd0;
         static constexpr uintptr_t JobName = 0x18;
         static constexpr uintptr_t JobStart = 0xc8;
         static constexpr uintptr_t MaxFPS = 0xb0;
         static constexpr uintptr_t Pointer = 0x8f17a58;
    }

    namespace Team {
         static constexpr uintptr_t BrickColor = 0xa0;
    }

    namespace TechniqueArray {
         static constexpr uintptr_t BeginOffset = 0x0;
         static constexpr uintptr_t EndOffset = 0x8;
    }

    namespace Terrain {
         static constexpr uintptr_t GrassLength = 0x1d8;
         static constexpr uintptr_t MaterialColors = 0x4a8;
         static constexpr uintptr_t WaterColor = 0x1c8;
         static constexpr uintptr_t WaterReflectance = 0x1e0;
         static constexpr uintptr_t WaterTransparency = 0x1e4;
         static constexpr uintptr_t WaterWaveSize = 0x1e8;
         static constexpr uintptr_t WaterWaveSpeed = 0x1ec;
    }

    namespace Textures {
         static constexpr uintptr_t Decal_Texture = 0x1c8;
         static constexpr uintptr_t Texture_Texture = 0x1c8;
    }

    namespace Tool {
         static constexpr uintptr_t CanBeDropped = 0x4a8;
         static constexpr uintptr_t Enabled = 0x4a9;
         static constexpr uintptr_t Grip = 0x49c;
         static constexpr uintptr_t ManualActivationOnly = 0x4aa;
         static constexpr uintptr_t RequiresHandle = 0x4a3;
         static constexpr uintptr_t TextureId = 0x350;
         static constexpr uintptr_t Tooltip = 0x458;
    }

    namespace UnionOperation {
         static constexpr uintptr_t AssetId = 0x310;
    }

    namespace UserInputService {
         static constexpr uintptr_t WindowInputState = 0x288;
    }

    namespace VehicleSeat {
         static constexpr uintptr_t MaxSpeed = 0x210;
         static constexpr uintptr_t SteerFloat = 0x214;
         static constexpr uintptr_t ThrottleFloat = 0x218;
         static constexpr uintptr_t Torque = 0x21c;
         static constexpr uintptr_t TurnSpeed = 0x220;
    }

    namespace VisualEngine {
         static constexpr uintptr_t Dimensions = 0xb10;
         static constexpr uintptr_t FakeDataModel = 0xaf0;
         static constexpr uintptr_t Pointer = 0x8a07518;
         static constexpr uintptr_t RenderView = 0xc50;
         static constexpr uintptr_t ViewMatrix = 0x1b0;
    }

    namespace Weld {
         static constexpr uintptr_t Part0 = 0x100;
         static constexpr uintptr_t Part1 = 0x110;
    }

    namespace WeldConstraint {
         static constexpr uintptr_t Part0 = 0xa0;
         static constexpr uintptr_t Part1 = 0xb0;
    }

    namespace WindowInputState {
         static constexpr uintptr_t CapsLock = 0x40;
         static constexpr uintptr_t CurrentTextBox = 0x48;
    }

    namespace Workspace {
         static constexpr uintptr_t CurrentCamera = 0x4a8;
         static constexpr uintptr_t DistributedGameTime = 0x4c8;
         static constexpr uintptr_t ReadOnlyGravity = 0x9f8;
         static constexpr uintptr_t World = 0x408;
    }

    namespace World {
         static constexpr uintptr_t AirProperties = 0x228;
         static constexpr uintptr_t FallenPartsDestroyHeight = 0x204;
         static constexpr uintptr_t Gravity = 0x210;
         static constexpr uintptr_t Primitives = 0x298;
         static constexpr uintptr_t worldStepsPerSec = 0x870;
    }

    namespace WorldRoot {
         // Live-validated on version-4ea8e85481e34f46: FunctionDescriptor native is +0xB0.
         static constexpr uintptr_t RaycastBoundDesc = 0x858fbe0;
         static constexpr uintptr_t RaycastBoundFn = 0xB0;
    }
}

