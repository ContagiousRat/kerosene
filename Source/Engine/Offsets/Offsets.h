#pragma once
/* merged: imtheo version-a6be0dc9d0dd480e + local extensions */

#include <cstdint>
#include <string>
#include "Core/WebAuth/skStr.h"
namespace Offsets {
    namespace FakeDataModel {
        inline constexpr std::uintptr_t RealDataModel = 0x1F8;
        inline constexpr std::uintptr_t Pointer = 0x8F87688;
    }

    namespace TaskScheduler {
        inline constexpr std::uintptr_t Pointer = 0x8F17A58;
        inline constexpr std::uintptr_t JobStart = 0xC8;
        inline constexpr std::uintptr_t JobEnd = 0xD0;
        inline constexpr std::uintptr_t JobName = 0x18;
        inline constexpr std::uintptr_t MaxFPS = 0xB0;
    }

    namespace VisualEngine {
        inline constexpr std::uintptr_t Pointer = 0x8A07518;
        inline constexpr std::uintptr_t Dimensions = 0xB10;
        inline constexpr std::uintptr_t ViewMatrix = 0x1B0;
        inline constexpr std::uintptr_t RenderView = 0xC50;
        inline constexpr std::uintptr_t FakeDataModel = 0xAF0;
    }

    namespace RenderView {
        inline constexpr std::uintptr_t VisualEngine = 0x20;
        inline constexpr std::uintptr_t DeviceD3D11 = 0x10;
    }

    namespace Instance {
        inline constexpr std::uintptr_t ClassDescriptor = 0x18;
        inline constexpr std::uintptr_t ClassName = 0x8;
        inline constexpr std::uintptr_t ChildrenStart = 0x70;
        inline constexpr std::uintptr_t ChildrenEnd = 0x8;
        inline constexpr std::uintptr_t NameContainer = 0x68;
        inline constexpr std::uintptr_t Name = 0x0;
        inline constexpr std::uintptr_t Parent = 0x60;
        inline constexpr std::uintptr_t This = 0x8;
        inline constexpr std::uintptr_t ChildrenStride = 0x10;
        inline constexpr std::uintptr_t ClassBase = 0x1B8;
    }

    namespace Misc {
        inline constexpr std::uintptr_t StringLength = 0x10;
        inline constexpr std::uintptr_t Adornee = 0xD8;
        inline constexpr std::uintptr_t Value = 0xA0;
        inline constexpr std::uintptr_t AnimationId = 0xA8;
    }

    namespace DataModel {
        inline constexpr std::uintptr_t PlaceId = 0x1A0;
        inline constexpr std::uintptr_t GameId = 0x198;
        inline constexpr std::uintptr_t CreatorId = 0x190;
        inline constexpr std::uintptr_t GameLoaded = 0x5B8;
        inline constexpr std::uintptr_t JobId = 0x108;
        inline constexpr std::uintptr_t Workspace = 0x168;
        inline constexpr std::uintptr_t PlaceVersion = 0x1BC;
        inline constexpr std::uintptr_t ServerIP = 0x5A0;
        inline constexpr std::uintptr_t ToRenderView1 = 0x1D8;
        inline constexpr std::uintptr_t ToRenderView2 = 0x8;
        inline constexpr std::uintptr_t ToRenderView3 = 0x28;
        inline constexpr std::uintptr_t PrimitiveCount = 0x430;
    }

    namespace RunService {
        inline constexpr std::uintptr_t HeartbeatTask = 0xD8;
        inline constexpr std::uintptr_t HeartbeatFPS = 0xC8;
    }

    namespace RenderJob {
        inline constexpr std::uintptr_t RenderView = 0x1E0;
        inline constexpr std::uintptr_t FakeDataModel = 0x38;
        inline constexpr std::uintptr_t RealDataModel = 0x1F0;
    }

    namespace Workspace {
        inline constexpr std::uintptr_t World = 0x408;
        inline constexpr std::uintptr_t ReadOnlyGravity = 0x9F8;
        inline constexpr std::uintptr_t DistributedGameTime = 0x4C8;
        inline constexpr std::uintptr_t CurrentCamera = 0x4A8;
    }

    namespace World {
        inline constexpr std::uintptr_t Gravity = 0x210;
        inline constexpr std::uintptr_t worldStepsPerSec = 0x870;
        inline constexpr std::uintptr_t FallenPartsDestroyHeight = 0x204;
        inline constexpr std::uintptr_t AirProperties = 0x228;
        inline constexpr std::uintptr_t Primitives = 0x298;
    }

    namespace AirProperties {
        inline constexpr std::uintptr_t AirDensity = 0x18;
        inline constexpr std::uintptr_t GlobalWind = 0x3C;
    }

    namespace Terrain {
        inline constexpr std::uintptr_t GrassLength = 0x1D8;
        inline constexpr std::uintptr_t WaterReflectance = 0x1E0;
        inline constexpr std::uintptr_t WaterTransparency = 0x1E4;
        inline constexpr std::uintptr_t WaterWaveSize = 0x1E8;
        inline constexpr std::uintptr_t WaterWaveSpeed = 0x1EC;
        inline constexpr std::uintptr_t WaterColor = 0x1C8;
        inline constexpr std::uintptr_t MaterialColors = 0x4A8;
    }

    namespace MaterialColors {
        inline constexpr std::uintptr_t Asphalt = 0x30;
        inline constexpr std::uintptr_t Basalt = 0x27;
        inline constexpr std::uintptr_t Brick = 0xF;
        inline constexpr std::uintptr_t Cobblestone = 0x33;
        inline constexpr std::uintptr_t Concrete = 0xC;
        inline constexpr std::uintptr_t CrackedLava = 0x2D;
        inline constexpr std::uintptr_t Glacier = 0x1B;
        inline constexpr std::uintptr_t Grass = 0x6;
        inline constexpr std::uintptr_t Ground = 0x2A;
        inline constexpr std::uintptr_t Ice = 0x36;
        inline constexpr std::uintptr_t LeafyGrass = 0x39;
        inline constexpr std::uintptr_t Limestone = 0x3F;
        inline constexpr std::uintptr_t Mud = 0x24;
        inline constexpr std::uintptr_t Pavement = 0x42;
        inline constexpr std::uintptr_t Rock = 0x18;
        inline constexpr std::uintptr_t Salt = 0x3C;
        inline constexpr std::uintptr_t Sand = 0x12;
        inline constexpr std::uintptr_t Sandstone = 0x21;
        inline constexpr std::uintptr_t Slate = 0x9;
        inline constexpr std::uintptr_t Snow = 0x1E;
        inline constexpr std::uintptr_t WoodPlanks = 0x15;
    }

    namespace Sound {
        inline constexpr std::uintptr_t SoundId = 0xB0;
        inline constexpr std::uintptr_t RollOffMaxDistance = 0x100;
        inline constexpr std::uintptr_t RollOffMinDistance = 0x104;
        inline constexpr std::uintptr_t PlaybackSpeed = 0xFC;
        inline constexpr std::uintptr_t Volume = 0x110;
        inline constexpr std::uintptr_t SoundGroup = 0xD0;
        inline constexpr std::uintptr_t IsPlaying = 0x118;
        inline constexpr std::uintptr_t Looped = 0x115;
    }

    namespace SpawnLocation {
        inline constexpr std::uintptr_t AllowTeamChangeOnTouch = 0x1D8;
        inline constexpr std::uintptr_t Enabled = 0x1D9;
        inline constexpr std::uintptr_t Neutral = 0x1DA;
        inline constexpr std::uintptr_t ForcefieldDuration = 0x1D0;
        inline constexpr std::uintptr_t TeamColor = 0x1D4;
    }

    namespace SurfaceAppearance {
        inline constexpr std::uintptr_t AlphaMode = 0x1D8;
        inline constexpr std::uintptr_t Color = 0x1C0;
        inline constexpr std::uintptr_t ColorMap = 0xB0;
        inline constexpr std::uintptr_t EmissiveMaskContent = 0xE0;
        inline constexpr std::uintptr_t EmissiveStrength = 0x1DC;
        inline constexpr std::uintptr_t EmissiveTint = 0x1CC;
        inline constexpr std::uintptr_t MetalnessMap = 0x110;
        inline constexpr std::uintptr_t NormalMap = 0x140;
        inline constexpr std::uintptr_t RoughnessMap = 0x170;
    }

    namespace ParticleEmitter {
        inline constexpr std::uintptr_t Brightness = 0x544;
        inline constexpr std::uintptr_t LightEmission = 0x560;
        inline constexpr std::uintptr_t LightInfluence = 0x564;
        inline constexpr std::uintptr_t Texture = 0x498;
        inline constexpr std::uintptr_t ZOffset = 0x58C;
        inline constexpr std::uintptr_t Lifetime = 0x50C;
        inline constexpr std::uintptr_t Rate = 0x570;
        inline constexpr std::uintptr_t Rotation = 0x51C;
        inline constexpr std::uintptr_t RotSpeed = 0x514;
        inline constexpr std::uintptr_t Speed = 0x524;
        inline constexpr std::uintptr_t SpreadAngle = 0x52C;
        inline constexpr std::uintptr_t Acceleration = 0x4E8;
        inline constexpr std::uintptr_t Drag = 0x548;
        inline constexpr std::uintptr_t TimeScale = 0x584;
        inline constexpr std::uintptr_t VelocityInheritance = 0x588;
    }

    namespace Beam {
        inline constexpr std::uintptr_t Brightness = 0x168;
        inline constexpr std::uintptr_t LightEmission = 0x174;
        inline constexpr std::uintptr_t LightInfluence = 0x178;
        inline constexpr std::uintptr_t Texture = 0x128;
        inline constexpr std::uintptr_t TextureLength = 0x184;
        inline constexpr std::uintptr_t TextureSpeed = 0x18C;
        inline constexpr std::uintptr_t ZOffset = 0x198;
        inline constexpr std::uintptr_t Attachment0 = 0x148;
        inline constexpr std::uintptr_t Attachment1 = 0x158;
        inline constexpr std::uintptr_t CurveSize0 = 0x16C;
        inline constexpr std::uintptr_t CurveSize1 = 0x170;
        inline constexpr std::uintptr_t Width0 = 0x190;
        inline constexpr std::uintptr_t Width1 = 0x194;
    }

    namespace Player {
        inline constexpr std::uintptr_t LocalPlayer = 0x118;
        inline constexpr std::uintptr_t UserId = 0xB8;
        inline constexpr std::uintptr_t DisplayName = 0x120;
        inline constexpr std::uintptr_t HealthDisplayDistance = 0x3C0;
        inline constexpr std::uintptr_t NameDisplayDistance = 0x3D0;
        inline constexpr std::uintptr_t ModelInstance = 0x2C0;
        inline constexpr std::uintptr_t Team = 0x300;
        inline constexpr std::uintptr_t TeamColor = 0x3D8;
        inline constexpr std::uintptr_t LocaleId = 0x760;
        inline constexpr std::uintptr_t AccountAge = 0x384;
        inline constexpr std::uintptr_t MinZoomDistance = 0x394;
        inline constexpr std::uintptr_t MaxZoomDistance = 0x390;
        inline constexpr std::uintptr_t CameraMode = 0x398;
        inline constexpr std::uintptr_t Mouse = 0x1330;
    }

    namespace Team {
        inline constexpr std::uintptr_t BrickColor = 0xA0;
    }

    namespace Humanoid {
        inline constexpr std::uintptr_t Health = 0x184;
        inline constexpr std::uintptr_t MaxHealth = 0x1A0;
        inline constexpr std::uintptr_t Walkspeed = 0x1C8;
        inline constexpr std::uintptr_t WalkspeedCheck = 0x39C;
        inline constexpr std::uintptr_t JumpPower = 0x19C;
        inline constexpr std::uintptr_t JumpHeight = 0x198;
        inline constexpr std::uintptr_t HipHeight = 0x188;
        inline constexpr std::uintptr_t MaxSlopeAngle = 0x1A4;
        inline constexpr std::uintptr_t SeatPart = 0xF0;
        inline constexpr std::uintptr_t HumanoidRootPart = 0x460;
        inline constexpr std::uintptr_t CameraOffset = 0x110;
        inline constexpr std::uintptr_t HealthDisplayDistance = 0x17C;
        inline constexpr std::uintptr_t NameDisplayDistance = 0x1A8;
        inline constexpr std::uintptr_t DisplayDistanceType = 0x174;
        inline constexpr std::uintptr_t HealthDisplayType = 0x180;
        inline constexpr std::uintptr_t NameOcclusion = 0x1AC;
        inline constexpr std::uintptr_t DisplayName = 0xA0;
        inline constexpr std::uintptr_t MoveDirection = 0x134;
        inline constexpr std::uintptr_t RigType = 0x1B8;
        inline constexpr std::uintptr_t Jump = 0x1D4;
        inline constexpr std::uintptr_t Sit = 0x1D6;
        inline constexpr std::uintptr_t PlatformStand = 0x1D5;
        inline constexpr std::uintptr_t UseJumpPower = 0x1D9;
        inline constexpr std::uintptr_t AutomaticScalingEnabled = 0x1CE;
        inline constexpr std::uintptr_t BreakJointsOnDeath = 0x1D0;
        inline constexpr std::uintptr_t EvaluateStateMachine = 0x1D1;
        inline constexpr std::uintptr_t RequiresNeck = 0x1D6;
        inline constexpr std::uintptr_t AutoJumpEnabled = 0x1CC;
        inline constexpr std::uintptr_t AutoRotate = 0x1CD;
        inline constexpr std::uintptr_t IsWalking = 0xA3E;
        inline constexpr std::uintptr_t MoveToPoint = 0x158;
        inline constexpr std::uintptr_t MoveToPart = 0x100;
        inline constexpr std::uintptr_t WalkTimer = 0x3E8;
        inline constexpr std::uintptr_t HumanoidState = 0x8A8;
        inline constexpr std::uintptr_t HumanoidStateID = 0x20;
        inline constexpr std::uintptr_t FloorMaterial = 0x178;
        inline constexpr std::uintptr_t TargetPoint = 0x140;
    }

    namespace Seat {
        inline constexpr std::uintptr_t Occupant = 0x200;
    }

    namespace VehicleSeat {
        inline constexpr std::uintptr_t MaxSpeed = 0x210;
        inline constexpr std::uintptr_t SteerFloat = 0x214;
        inline constexpr std::uintptr_t ThrottleFloat = 0x218;
        inline constexpr std::uintptr_t Torque = 0x21C;
        inline constexpr std::uintptr_t TurnSpeed = 0x220;
    }

    namespace StatsItem {
        inline constexpr std::uintptr_t Value = 0x98;
    }

    namespace Tool {
        inline constexpr std::uintptr_t Tooltip = 0x458;
        inline constexpr std::uintptr_t TextureId = 0x350;
        inline constexpr std::uintptr_t Grip = 0x49C;
        inline constexpr std::uintptr_t Enabled = 0x4A9;
        inline constexpr std::uintptr_t CanBeDropped = 0x4A8;
        inline constexpr std::uintptr_t ManualActivationOnly = 0x4AA;
        inline constexpr std::uintptr_t RequiresHandle = 0x4AB;
    }

    namespace Clothing {
        inline constexpr std::uintptr_t Template = 0xE8;
        inline constexpr std::uintptr_t Color3 = 0x108;
    }

    namespace CharacterMesh {
        inline constexpr std::uintptr_t BaseTextureId = 0xB0;
        inline constexpr std::uintptr_t OverlayTextureId = 0x110;
        inline constexpr std::uintptr_t MeshId = 0xE0;
        inline constexpr std::uintptr_t BodyPart = 0x130;
    }

    namespace Camera {
        inline constexpr std::uintptr_t Rotation = 0xC0;
        inline constexpr std::uintptr_t Position = 0xE4;
        inline constexpr std::uintptr_t CameraSubject = 0xB0;
        inline constexpr std::uintptr_t FieldOfView = 0x128;
        inline constexpr std::uintptr_t ImagePlaneDepth = 0x2D4;
        inline constexpr std::uintptr_t CameraType = 0x120;
        inline constexpr std::uintptr_t Viewport = 0x284;
        inline constexpr std::uintptr_t ViewportSize = 0x2C4;
        inline constexpr std::uintptr_t CFrame = 0xC0;
        inline constexpr std::uintptr_t Focus = 0xF0;
    }

    namespace BasePart {
        inline constexpr std::uintptr_t Primitive = 0x178;
        inline constexpr std::uintptr_t Transparency = 0x118;
        inline constexpr std::uintptr_t Color3 = 0x11C;
        inline constexpr std::uintptr_t Massless = 0x122;
        inline constexpr std::uintptr_t CastShadow = 0x120;
        inline constexpr std::uintptr_t Locked = 0x121;
        inline constexpr std::uintptr_t Reflectance = 0xF4;
        inline constexpr std::uintptr_t ClusterNode = 0x180;
        inline constexpr std::uintptr_t LocalTransparencyModifier = 0x110;
    }

    namespace Primitive {
        inline constexpr std::uintptr_t Position = 0xD4;
        inline constexpr std::uintptr_t Validate = 0x6;
        inline constexpr std::uintptr_t Owner = 0x220;
        inline constexpr std::uintptr_t Size = 0x1C4;
        inline constexpr std::uintptr_t Rotation = 0xB0;
        inline constexpr std::uintptr_t Flags = 0x1BE;
        inline constexpr std::uintptr_t AssemblyLinearVelocity = 0xE0;
        inline constexpr std::uintptr_t AssemblyAngularVelocity = 0xEC;
        inline constexpr std::uintptr_t CFrame = 0xB0;
    }

    namespace PrimitiveFlags {
        inline constexpr std::uintptr_t Anchored = 0x2;
        inline constexpr std::uintptr_t CanCollide = 0x8;
        inline constexpr std::uintptr_t CanTouch = 0x10;
        inline constexpr std::uintptr_t CanQuery = 0x20;
    }

    namespace MeshPart {
        inline constexpr std::uintptr_t MeshId = 0x310;
        inline constexpr std::uintptr_t Texture = 0x340;
        inline constexpr std::uintptr_t MeshContent = 0x310;
    }

    namespace Model {
        inline constexpr std::uintptr_t PrimaryPart = 0x248;
        inline constexpr std::uintptr_t Scale = 0x134;
    }

    namespace SpecialMesh {
        inline constexpr std::uintptr_t Scale = 0xAC;
        inline constexpr std::uintptr_t MeshId = 0xE0;
        inline constexpr std::uintptr_t Offset = 0x9C;
    }

    namespace Attachment {
        inline constexpr std::uintptr_t Position = 0xAC;
    }

    namespace Weld {
        inline constexpr std::uintptr_t Part0 = 0x100;
        inline constexpr std::uintptr_t Part1 = 0x110;
    }

    namespace WeldConstraint {
        inline constexpr std::uintptr_t Part0 = 0xA0;
        inline constexpr std::uintptr_t Part1 = 0xB0;
    }

    namespace UnionOperation {
        inline constexpr std::uintptr_t AssetId = 0x310;
    }

    namespace MouseService {
        inline constexpr std::uintptr_t InputObject = 0xE8;
        inline constexpr std::uintptr_t InputObject2 = 0xF8;
        inline constexpr std::uintptr_t MousePosition = 0xBC;
    }

    namespace PlayerMouse {
        inline constexpr std::uintptr_t Workspace = 0x138;
        inline constexpr std::uintptr_t Icon = 0xB0;
    }

    namespace GuiObject {
        inline constexpr std::uintptr_t ScreenGui_Enabled = 0x404;
        inline constexpr std::uintptr_t Position = 0x2A8;
        inline constexpr std::uintptr_t Size = 0x2C8;
        inline constexpr std::uintptr_t Visible = 0x78D;
        inline constexpr std::uintptr_t Image = 0x670;
        inline constexpr std::uintptr_t Text = 0xA30;
        inline constexpr std::uintptr_t RichText = 0x7C8;
        inline constexpr std::uintptr_t BackgroundColor3 = 0x2D8;
        inline constexpr std::uintptr_t BorderColor3 = 0x2E4;
        inline constexpr std::uintptr_t TextColor3 = 0xAE0;
        inline constexpr std::uintptr_t LayoutOrder = 0x314;
        inline constexpr std::uintptr_t ZIndex = 0x33C;
        inline constexpr std::uintptr_t BackgroundTransparency = 0x2FC;
        inline constexpr std::uintptr_t Rotation = 0xD0;
    }

    namespace GuiBase2D {
        inline constexpr std::uintptr_t AbsoluteSize = 0xFC;
        inline constexpr std::uintptr_t AbsolutePosition = 0xF4;
        inline constexpr std::uintptr_t AbsoluteRotation = 0xD0;
    }

    namespace UserInputService {
        inline constexpr std::uintptr_t WindowInputState = 0x288;
    }

    namespace WindowInputState {
        inline constexpr std::uintptr_t CurrentTextBox = 0x48;
        inline constexpr std::uintptr_t CapsLock = 0x40;
    }

    namespace Textures {
        inline constexpr std::uintptr_t Decal_Texture = 0x1C8;
        inline constexpr std::uintptr_t Texture_Texture = 0x1C8;
    }

    namespace Lighting {
        inline constexpr std::uintptr_t ClockTime = 0xB0;
        inline constexpr std::uintptr_t Brightness = 0x100;
        inline constexpr std::uintptr_t EnvironmentDiffuseScale = 0x104;
        inline constexpr std::uintptr_t EnvironmentSpecularScale = 0x108;
        inline constexpr std::uintptr_t FogStart = 0x118;
        inline constexpr std::uintptr_t FogEnd = 0x114;
        inline constexpr std::uintptr_t FogColor = 0xDC;
        inline constexpr std::uintptr_t Ambient = 0xB8;
        inline constexpr std::uintptr_t OutdoorAmbient = 0xE8;
        inline constexpr std::uintptr_t ColorShift_Top = 0xC4;
        inline constexpr std::uintptr_t ColorShift_Bottom = 0xD0;
        inline constexpr std::uintptr_t ExposureCompensation = 0x10C;
        inline constexpr std::uintptr_t GeographicLatitude = 0x11C;
        inline constexpr std::uintptr_t LightColor = 0x14C;
        inline constexpr std::uintptr_t GradientTop = 0x140;
        inline constexpr std::uintptr_t LightDirection = 0x158;
        inline constexpr std::uintptr_t GradientBottom = 0x180;
        inline constexpr std::uintptr_t GlobalShadows = 0x132;
        inline constexpr std::uintptr_t MoonPosition = 0x174;
        inline constexpr std::uintptr_t SunPosition = 0x168;
        inline constexpr std::uintptr_t Source = 0x164;
        inline constexpr std::uintptr_t Sky = 0x1B8;
    }

    namespace Sky {
        inline constexpr std::uintptr_t SkyboxBk = 0xE0;
        inline constexpr std::uintptr_t SkyboxDn = 0x110;
        inline constexpr std::uintptr_t SkyboxFt = 0x140;
        inline constexpr std::uintptr_t SkyboxLf = 0x170;
        inline constexpr std::uintptr_t SkyboxRt = 0x1A0;
        inline constexpr std::uintptr_t SkyboxUp = 0x1D0;
        inline constexpr std::uintptr_t SunAngularSize = 0x224;
        inline constexpr std::uintptr_t MoonAngularSize = 0x22C;
        inline constexpr std::uintptr_t SunTextureId = 0x200;
        inline constexpr std::uintptr_t MoonTextureId = 0xB0;
        inline constexpr std::uintptr_t SkyboxOrientation = 0x220;
        inline constexpr std::uintptr_t StarCount = 0x230;
        inline constexpr std::uintptr_t ShaderSetup = 0x1CC5240;
        inline constexpr std::uintptr_t DrawCube = 0x1CDE7C0;
        inline constexpr std::uintptr_t DrawAdv = 0x1CE90F0;
    }

    namespace Atmosphere {
        inline constexpr std::uintptr_t Density = 0xB8;
        inline constexpr std::uintptr_t Offset = 0xC4;
        inline constexpr std::uintptr_t Color = 0xA0;
        inline constexpr std::uintptr_t Decay = 0xAC;
        inline constexpr std::uintptr_t Glare = 0xBC;
        inline constexpr std::uintptr_t Haze = 0xC0;
    }

    namespace BloomEffect {
        inline constexpr std::uintptr_t Intensity = 0xA0;
        inline constexpr std::uintptr_t Size = 0xA4;
        inline constexpr std::uintptr_t Threshold = 0xA8;
        inline constexpr std::uintptr_t Enabled = 0x98;
    }

    namespace DepthOfFieldEffect {
        inline constexpr std::uintptr_t FocusDistance = 0xA4;
        inline constexpr std::uintptr_t FarIntensity = 0xA0;
        inline constexpr std::uintptr_t NearIntensity = 0xAC;
        inline constexpr std::uintptr_t InFocusRadius = 0xA8;
        inline constexpr std::uintptr_t Enabled = 0x98;
    }

    namespace SunRaysEffect {
        inline constexpr std::uintptr_t Intensity = 0xA0;
        inline constexpr std::uintptr_t Spread = 0xA4;
        inline constexpr std::uintptr_t Enabled = 0x98;
    }

    namespace ColorCorrectionEffect {
        inline constexpr std::uintptr_t Brightness = 0xDC;
        inline constexpr std::uintptr_t Contrast = 0xE4;
        inline constexpr std::uintptr_t TintColor = 0xD0;
        inline constexpr std::uintptr_t Enabled = 0x98;
    }

    namespace ColorGradingEffect {
        inline constexpr std::uintptr_t TonemapperPreset = 0xA0;
        inline constexpr std::uintptr_t Enabled = 0x98;
    }

    namespace BlurEffect {
        inline constexpr std::uintptr_t Size = 0xA0;
        inline constexpr std::uintptr_t Enabled = 0x98;
    }

    namespace ProximityPrompt {
        inline constexpr std::uintptr_t ActionText = 0x98;
        inline constexpr std::uintptr_t ObjectText = 0xB8;
        inline constexpr std::uintptr_t HoldDuration = 0x108;
        inline constexpr std::uintptr_t MaxActivationDistance = 0x110;
        inline constexpr std::uintptr_t KeyCode = 0x10C;
        inline constexpr std::uintptr_t GamepadKeyCode = 0x104;
        inline constexpr std::uintptr_t Enabled = 0x11E;
        inline constexpr std::uintptr_t RequiresLineOfSight = 0x11F;
    }

    namespace ClickDetector {
        inline constexpr std::uintptr_t MaxActivationDistance = 0xD0;
        inline constexpr std::uintptr_t MouseIcon = 0xB0;
    }

    namespace DragDetector {
        inline constexpr std::uintptr_t ReferenceInstance = 0x1B8;
        inline constexpr std::uintptr_t MaxActivationDistance = 0xD0;
        inline constexpr std::uintptr_t MaxDragAngle = 0x270;
        inline constexpr std::uintptr_t MaxDragTranslation = 0x234;
        inline constexpr std::uintptr_t MinDragAngle = 0x27C;
        inline constexpr std::uintptr_t MinDragTranslation = 0x240;
        inline constexpr std::uintptr_t ActivatedCursorIcon = 0x188;
        inline constexpr std::uintptr_t CursorIcon = 0xB0;
        inline constexpr std::uintptr_t MaxForce = 0x274;
        inline constexpr std::uintptr_t MaxTorque = 0x278;
        inline constexpr std::uintptr_t Responsiveness = 0x288;
    }

    namespace AnimationTrack {
        inline constexpr std::uintptr_t Animation = 0xA0;
        inline constexpr std::uintptr_t Animator = 0xF8;
        inline constexpr std::uintptr_t Speed = 0xBC;
        inline constexpr std::uintptr_t TimePosition = 0xC0;
        inline constexpr std::uintptr_t Looped = 0xCD;
        inline constexpr std::uintptr_t IsPlaying = 0xA48;
    }

    namespace Animator {
        inline constexpr std::uintptr_t ActiveAnimations = 0x920;
    }

    namespace LocalScript {
        inline constexpr std::uintptr_t GUID = 0xB8;
        inline constexpr std::uintptr_t Hash = 0x188;
    }

    namespace ByteCode {
        inline constexpr std::uintptr_t Size = 0x20;
        inline constexpr std::uintptr_t Pointer = 0x10;
    }

    namespace ModuleScript {
        inline constexpr std::uintptr_t GUID = 0xB8;
        inline constexpr std::uintptr_t ByteCode = 0x680;
    }

    namespace Script {
        inline constexpr std::uintptr_t GUID = 0xB8;
        inline constexpr std::uintptr_t Hash = 0x188;
    }

    namespace GCObject {
        inline constexpr std::uintptr_t tt = 0x1;
        inline constexpr std::uintptr_t marked = 0x1;
        inline constexpr std::uintptr_t memcat = 0x2;
        inline constexpr std::uintptr_t FIXEDBIT = 0x3;
    }

    namespace LuaVM {
        inline constexpr std::uintptr_t SetGC = 0x8;
        inline constexpr std::uintptr_t collectgarbage = 0x206A840;
        inline constexpr std::uintptr_t lua_gc = 0x2407640;
    }

    namespace TString {
        inline constexpr std::uintptr_t len = 0x14;
        inline constexpr std::uintptr_t data = 0x18;
        inline constexpr std::uintptr_t hash = 0x10;
    }

    namespace Luau {
        inline constexpr std::uintptr_t NumberType = 0x3;
        inline constexpr std::uintptr_t StringType = 0x5;
        inline constexpr std::uintptr_t TableType = 0xE;
        inline constexpr std::uintptr_t TStringTag = 0x1;
        inline constexpr std::uintptr_t TStringHash = 0x10;
        inline constexpr std::uintptr_t TStringLen = 0x14;
        inline constexpr std::uintptr_t TStringData = 0x18;
        inline constexpr std::uintptr_t TValueTag = 0xC;
        inline constexpr std::uintptr_t NodeKey = 0x10;
        inline constexpr std::uintptr_t NodeKeyTag = 0x1C;
        inline constexpr std::uintptr_t TableTag = 0x1;
        inline constexpr std::uintptr_t TableLsizenode = 0x6;
        inline constexpr std::uintptr_t TableNode = 0x18;
        inline constexpr std::uintptr_t NodeSize = 0x20;
    }

    namespace lua_State {
        inline constexpr std::uintptr_t global = 0xA0;
        inline constexpr std::uintptr_t top = 0x20;
        inline constexpr std::uintptr_t base = 0x28;
        inline constexpr std::uintptr_t ci = 0xA8;
    }

    namespace global_State {
        inline constexpr std::uintptr_t mainthread = 0x3C0;
    }

    namespace Closure {
        inline constexpr std::uintptr_t isC = 0x4;
    }

    namespace MeshContentProvider {
        inline constexpr std::uintptr_t LRUHolder = 0xC0;
    }

    namespace LRUHolder {
        inline constexpr std::uintptr_t MemEnforcedLRUCache = 0x20;
    }

    namespace MemEnforcedLRUCache {
        inline constexpr std::uintptr_t Head = 0x8;
    }

    namespace LRUNode {
        inline constexpr std::uintptr_t Next = 0x0;
        inline constexpr std::uintptr_t AssetID = 0x10;
        inline constexpr std::uintptr_t CachedItem = 0x40;
    }

    namespace CachedItem {
        inline constexpr std::uintptr_t FileMeshData = 0x40;
    }

    namespace FileMeshData {
        inline constexpr std::uintptr_t AABBMin = 0x180;
        inline constexpr std::uintptr_t AABBMax = 0x18C;
        inline constexpr std::uintptr_t Vertices = 0x0;
        inline constexpr std::uintptr_t VerticesEnd = 0x8;
        inline constexpr std::uintptr_t Faces = 0x30;
        inline constexpr std::uintptr_t FacesEnd = 0x38;
        inline constexpr std::uintptr_t VertexStride = 0x18;
        inline constexpr std::uintptr_t FaceStride = 0xC;
    }

    namespace Raycast {
        inline constexpr std::uintptr_t RaycastBoundDesc = 0x86FB760;
        inline constexpr std::uintptr_t RaycastDescriptorRva = 0x86FB760;
        inline constexpr std::uintptr_t RaycastBoundFn = 0xB0;
        inline constexpr std::uintptr_t RaycastBoundFnRva = 0xD16F20;
    }

    namespace WorldRoot {
        inline constexpr std::uintptr_t RaycastBoundDesc = 0x86FB760;
        inline constexpr std::uintptr_t RaycastDescriptorRva = 0x86FB760;
        inline constexpr std::uintptr_t RaycastBoundFn = 0xB0;
        inline constexpr std::uintptr_t RaycastBoundFnRva = 0xD16F20;
    }

    namespace FastClusterEntity {
        inline constexpr std::uintptr_t VTableRva = 0x7220F20;
        inline constexpr std::uintptr_t ContextPtr = 0x8;
        inline constexpr std::uintptr_t RenderQueueId = 0x10;
        inline constexpr std::uintptr_t AlphaByte = 0x14;
        inline constexpr std::uintptr_t MaterialPtr = 0x20;
        inline constexpr std::uintptr_t DecalMaterialPtr = 0x48;
        inline constexpr std::uintptr_t TechniqueArrayPtr = 0x70;
        inline constexpr std::uintptr_t PrimitiveIndexArrayPtr = 0x80;
        inline constexpr std::uintptr_t BBoxMinX = 0x98;
        inline constexpr std::uintptr_t BBoxMinY = 0x9C;
        inline constexpr std::uintptr_t BBoxMinZ = 0xA0;
        inline constexpr std::uintptr_t BBoxMaxX = 0xA4;
        inline constexpr std::uintptr_t BBoxMaxY = 0xA8;
        inline constexpr std::uintptr_t BBoxMaxZ = 0xAC;
        inline constexpr std::uintptr_t MeshVTableRva = 0x71BBF98;
    }

    namespace TechniqueArray {
        inline constexpr std::uintptr_t BeginOffset = 0x0;
        inline constexpr std::uintptr_t EndOffset = 0x8;
        inline constexpr std::uintptr_t EntryStride = 0x88;
    }

    namespace MaterialLayer {
        inline constexpr std::uintptr_t Stride = 0x88;
        inline constexpr std::uintptr_t FillModeByte = 0x11;
        inline constexpr std::uintptr_t MatFlags = 0x18;
        inline constexpr std::uintptr_t Param = 0x1C;
        inline constexpr std::uintptr_t Flags2 = 0x20;
        inline constexpr std::uintptr_t ColorData = 0x24;
    }

    namespace FastCluster {
        inline constexpr std::uintptr_t TechniqueBegin = 0x0;
        inline constexpr std::uintptr_t TechniqueEnd = 0x8;
        inline constexpr std::uintptr_t MaterialStride = 0x88;
        inline constexpr std::uintptr_t MaterialFillMode = 0x11;
        inline constexpr std::uintptr_t MaterialMatFlags = 0x18;
        inline constexpr std::uintptr_t MaterialParam = 0x1C;
        inline constexpr std::uintptr_t MaterialFlags = 0x20;
        inline constexpr std::uintptr_t MaterialColor = 0x24;
        inline constexpr std::uintptr_t VTableRva = 0x721FC00;
        inline constexpr std::uintptr_t VTableRvaSub = 0x721FAC8;
        inline constexpr std::uintptr_t Subobject = 0x90;
        inline constexpr std::uintptr_t BindingSubobject = 0x138;
        inline constexpr std::uintptr_t EntityBegin = 0x48;
        inline constexpr std::uintptr_t EntityEnd = 0x50;
    }

    namespace FastClusterBinding {
        inline constexpr std::uintptr_t VTableRva = 0x7220E48;
        inline constexpr std::uintptr_t Owner = 0x10;
        inline constexpr std::uintptr_t Cluster = 0x60;
    }

    namespace InstancedBinding {
        inline constexpr std::uintptr_t VTableRva = 0x721ECF8;
        inline constexpr std::uintptr_t SpecialMeshVTableRva = 0x721EA40;
        inline constexpr std::uintptr_t Part = 0x10;
        inline constexpr std::uintptr_t Entity = 0x70;
    }

    namespace InstancedEntity {
        inline constexpr std::uintptr_t VTableRva = 0x721ECB0;
        inline constexpr std::uintptr_t MeshResource = 0x98;
        inline constexpr std::uintptr_t Bindings = 0xD0;
        inline constexpr std::uintptr_t BindingsEnd = 0xD8;
    }

    namespace MeshResource {
        inline constexpr std::uintptr_t VTableRva = 0x721C3E0;
        inline constexpr std::uintptr_t Ranges = 0xD0;
        inline constexpr std::uintptr_t RangeStride = 0x28;
    }

    namespace GeometryD3D11 {
        inline constexpr std::uintptr_t VTableRva = 0x71BBF98;
    }

    namespace DeviceD3D11Gfx {
        inline constexpr std::uintptr_t VTableRva = 0x71BB798;
        inline constexpr std::uintptr_t SwapChainDevice = 0xD8;
        inline constexpr std::uintptr_t ContextPtr = 0x198;
        inline constexpr std::uintptr_t SwapChainPtr = 0x80;
        inline constexpr std::uintptr_t ContextObj = 0x1E8;
        inline constexpr std::uintptr_t ContextObjVTableRva = 0x71BBC38;
        inline constexpr std::uintptr_t DevicePtr = 0x190;
        inline constexpr std::uintptr_t ContextObjToContext = 0x18;
        inline constexpr std::uintptr_t ContextObjDrawSlot = 0x1B;
    }

    namespace Legacy {
        inline constexpr std::uintptr_t FakeDataModelPointer = 0x8F87688;
        inline constexpr std::uintptr_t VisualEnginePointer = 0x8A07518;
    }

    namespace Attribute {
        inline constexpr std::uintptr_t ToNext = 0x10;
        inline constexpr std::uintptr_t ToValue = 0x20;
        inline constexpr std::uintptr_t ToNextAlt = 0x0;
        inline constexpr std::uintptr_t ToValueAlt = 0x30;
    }

    namespace IntValue {
        inline constexpr std::uintptr_t Value = 0xA0;
    }

    namespace NumberValue {
        inline constexpr std::uintptr_t Value = 0xA0;
    }

    namespace Value {
        inline constexpr std::uintptr_t Value = 0xA0;
    }

    namespace TextButton {
        inline constexpr std::uintptr_t Text = 0xA30;
    }
}
