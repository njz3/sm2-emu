// ██╗  ██╗███████╗██╗███████╗██╗  ██╗ ██████╗
// ██║ ██╔╝██╔════╝██║██╔════╝██║  ██║██╔═══██╗
// █████╔╝ █████╗  ██║███████╗███████║██║   ██║
// ██╔═██╗ ██╔══╝  ██║╚════██║██╔══██║██║   ██║
// ██║  ██╗███████╗██║███████║██║  ██║╚██████╔╝
// ╚═╝  ╚═╝╚══════╝╚═╝╚══════╝╚═╝  ╚═╝ ╚═════╝
//            継 承  ( k e i s h ō )
//
// A Sega Model 1, 2 & 3 arcade emulator.
// Copyright (c) 2025+ Daniel Martin (dmanlfc)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This header must not be removed. Keisho is licensed under the GNU General
// Public License, version 3 or later, with additional terms under section 7 of
// that licence. See LICENSE and NOTICE.
//
#pragma once

#include "core/log.h"
#include "core/types.h"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace sm2 {

/// How the finished native frame is magnified to the window at the present
/// stage. Present-stage state only (sampler/shader), so it switches live.
///
///   Nearest       -- point sampling; sharp but shimmers at non-integer scale.
///   Bilinear      -- smooth; soft on 2D text.
///   SharpBilinear -- nearest to the integer multiple, bilinear for the
///                    fractional remainder; sharp text without the shimmer.
///   Integer       -- snap to a whole native multiple (see AspectMode), nearest.
enum class ScalingMethod : u32 { Nearest, Bilinear, SharpBilinear, Integer };

/// Which rectangle the frame is fit into at the present stage.
///
///   FourThree   -- the arcade monitor's 4:3 (the raster was stretched to it).
///   SquarePixel -- the raw 496x384 (1.29:1); square pixels, slightly narrow.
///   Widescreen  -- 16:9: the 3D drawn wider, the 2D kept at 4:3 in the middle.
///   Stretch     -- fill the whole window, ignore aspect (no bars).
enum class AspectMode : u32 { FourThree, SquarePixel, Widescreen, Stretch };

/// The frame the picture is shown in and how the picture fills it, as
/// linuxloader's ASPECT_RATIO names them. The picture's own shape is 4:3 (16:9
/// when the 3D is drawn wide), or its raster's for Original.
///
///   Original          -- the frame and the picture the render resolution's shape.
///   FourThree, SixteenNine -- a frame of that shape, the whole picture inside
///                        at its proportions, black bars where the shapes differ.
///   *Stretch          -- the picture filling the frame, distorted.
///   *Crop             -- the picture filling the frame at its proportions, what
///                        spills out cut, or bent onto the edges (crop_barrel).
enum class AspectRatio : u32 {
    Original, FourThree, SixteenNine, FourThreeStretch, SixteenNineStretch,
    FourThreeCrop, SixteenNineCrop,
};

/// 3D texture filtering. Faithful is the hardware-accurate in-shader filtering;
/// Anisotropic sharpens obliquely-viewed surfaces. GPU-gated; falls back to
/// Faithful where unsupported.
enum class TextureFilter : u32 { Faithful, Anisotropic };

/// 2D layer upscaling. Faithful is the crisp nearest enlargement; Xbr/ScaleFx
/// are edge-directed pixel-art filters over the 2D tilemap layers. GPU-gated;
/// falls back to Faithful where unsupported.
enum class Upscale2D : u32 { Faithful, Xbr, ScaleFx };

/// 3D translucency. Stipple is the hardware's screen-locked checkerboard;
/// Blended draws those polygons as the 50% blend the stipple is trying to achieve.
/// GPU-gated; falls back to Stipple where unsupported.
enum class Translucency : u32 { Stipple, Blended };

/// Settings worth keeping between runs. Per-run options such as capture length
/// stay on the command line. A missing or empty file gives these defaults.
struct Config {
    // -- presentation ------------------------------------------------------

    /// Wait for vertical blank before presenting. Decides tearing, not pacing.
    /// Off by default: the software pacer sets the rate, and a blocking FIFO
    /// present quantises frame times to the refresh.
    bool vsync = false;

    /// Hold the machine to its own 57.5245 Hz; off runs as fast as the host can.
    bool throttle = true;

    bool fullscreen = false;
    /// In full screen, a borderless window covering the screen at the desktop's
    /// resolution (DISPLAY_MODE BORDERLESS, Keisho's full screen before there
    /// was a choice, so the default); off, the screen switched to the window
    /// size (DISPLAY_MODE FULLSCREEN, Supermodel's).
    bool borderless_fullscreen = true;
    /// "WxH": fullscreen at a lower mode the compositor scales up to the
    /// display (cheaper presents on slow GPUs); empty uses the display's own.
    std::string fullscreen_resolution;

    /// Show the FPS counter overlay in the top-right corner.
    bool show_fps = false;

    /// Software renderer: draw on a second thread, one frame behind. Forced
    /// off for captures.
    bool software_async = true;

    /// With software_async on a big.LITTLE host, draw on the slow cores.
    bool software_slow_cores = true;

    /// Model 3: build each frame on a second thread while the next one is
    /// emulated; shown one frame later.
    bool model3_async = true;

    /// Show brief on-screen notifications such as "State saved".
    bool show_notifications = true;

    /// Keep recent states so Backspace can step back through play.
    bool rewind = false;

    /// Memory the rewind history may use, in MiB.
    u32 rewind_buffer_mb = 128;

    /// Overlay language: a catalog name from lang/ ("de", "pt_BR"), "en", or
    /// "auto" to follow the system's preferred languages.
    std::string language = "auto";

    /// Overlay theme, by its key (see osd/ui/theme.h): "ink", "sunset",
    /// "paper", "arcade" or "contrast".
    std::string theme = "ink";

    /// Gun mode: the aiming crosshair, and the OS cursor hidden. Auto turns it
    /// on in a gun game, hiding the cursor while a player aims with the mouse
    /// or a light gun; On also hides the cursor in every game; Off never.
    enum class LightgunMode : u32 { Auto, On, Off };
    LightgunMode lightgun = LightgunMode::Auto;

    /// Draw Keisho's own aiming crosshair in light-gun mode. Independent of the
    /// mode itself, which still hides the cursor and enables the gun paths.
    bool lightgun_crosshair = true;

    /// Hide the white flash the gun games show on each shot.
    bool lightgun_hide_flash = false;

    /// A gamepad's stick points at the screen, centred at rest, instead of
    /// moving the crosshair like a mouse.
    bool lightgun_pad_centred = false;

    /// Fire the gun's recoil motor on each shot, for guns exposed as a
    /// force-feedback device. Strength is 0..100 percent.
    bool lightgun_recoil          = true;
    u32  lightgun_recoil_strength = 60;

    /// Sinden border: a solid frame the gun's camera tracks, drawn only in
    /// light-gun mode. Colour is 0xRRGGBB; thickness is in game-image pixels.
    bool sinden_border           = false;
    u32  sinden_border_colour    = 0xffffff;
    u32  sinden_border_thickness = 12;

    u32  window_width  = 992;
    u32  window_height = 768;

    /// Internal 3D render scale, 1..render::kMaxRenderScale (1 = native). GPU
    /// backends only; takes effect on the next launch.
    u32 render_scale = 1;

    /// Present-stage magnification and shape; both take effect live.
    ScalingMethod scaling_method = ScalingMethod::Nearest;
    /// FourThree, or Widescreen to draw the 3D wider (16:9). An older ini's
    /// SquarePixel and Stretch are read into aspect_ratio and display_stretch.
    AspectMode    aspect_mode    = AspectMode::FourThree;

    /// The frame and how the picture fills it (linuxloader's ASPECT_RATIO and
    /// its CROP_POSITION, CROP_BARREL, BARREL_CENTER, BARREL_RADIUS).
    AspectRatio aspect_ratio = AspectRatio::FourThree;
    /// The part a crop keeps: -100 left or top, 0 the middle, 100 right or bottom.
    s32  crop_position = 0;
    /// A crop's cut parts squeezed onto the edges, as on a cylinder seen face
    /// on, instead of cut: the whole picture stays visible.
    bool crop_barrel = false;
    /// The barrel's middle shown undistorted, percent of the frame (0..100).
    u32  barrel_center = 60;
    /// The cylinder's radius, percent of the frame (10..300): small bends hard
    /// near the edge, large squeezes almost evenly.
    u32  barrel_radius = 50;
    /// The frame stretched to the whole window (DISPLAY_MODE's *_STRETCH).
    bool display_stretch = false;

    /// Optional CRT cosmetic filter over the finished frame (scanlines, mask,
    /// glow, curvature), off by default. Strengths are 0..100 percent;
    /// curvature 0 is flat. Live-switchable.
    bool crt_enabled          = false;
    u32  crt_scanline_strength = 40;
    u32  crt_mask_strength     = 30;
    u32  crt_glow_strength     = 20;
    u32  crt_curvature         = 0;

    /// Picture brightness, 0..100: 50 is the arcade-fitted default, lower
    /// darker. Model 1/2 move their colour ramp; Model 3 scales the output.
    /// Live-switchable.
    u32 brightness = 50;

    /// Bezel artwork in fullscreen.
    bool bezel = false;

    /// Enhancements beyond the original hardware, GPU-gated. anisotropy is the
    /// 2..16 tap ceiling, clamped to the GPU maximum.
    TextureFilter texture_filter = TextureFilter::Faithful;
    u32           anisotropy     = 4;
    Upscale2D     upscale_2d     = Upscale2D::Faithful;
    Translucency  translucency   = Translucency::Stipple;

    /// Draw the scenery to the edge of the course instead of the arcade's
    /// short range, in the games that support it (Daytona USA). Live.
    bool extended_draw_distance = false;

    /// Replacement textures from <saves>/textures/<game>/load, and dumping
    /// every texture the 3D draws to <saves>/textures/<game>/dump.
    bool custom_textures = true;
    bool dump_textures   = false;

    /// Exact device name to prefer, as `--list-gpus` prints it. Empty picks the
    /// best-scoring device.
    std::string gpu;

    /// Preferred renderer: "software", "vulkan" or "opengl" (empty = build
    /// default). --graphics-backend overrides it; takes effect next launch.
    std::string graphics_backend;

    // -- steering wheel ----------------------------------------------------

    /// Read wheels and gamepads while the window is not in front.
    bool input_background = false;

    /// Read the keyboard while the window is not in front (Windows: raw
    /// input), Esc and the other shortcuts included, so that a game started
    /// behind a front end still quits on its key. No effect elsewhere.
    bool keyboard_background = false;

    /// Force feedback on a wheel that supports it. Off, the wheel still steers.
    bool wheel_ffb = true;

    /// The gain on the drive board's forces, 0..200 percent: at 100 the board's
    /// full power (63) gives the wheel's maximum torque, every force in
    /// proportion; 200 doubles them, the strongest saturating.
    u32 wheel_ffb_strength = 30;

    /// The Sega Rally / Daytona panel spring, 0..100 percent of Sega Rally's
    /// strongest torque (32) at the gain. Very light on a cabinet; the other
    /// panels have none.
    u32 wheel_panel_spring = 20;

    /// EPR-18261 boards: the motor power (0..63) below which there is no
    /// torque, and the power taken as the board's full one. Linear in between.
    u32 wheel_indy_deadband   = 0;
    u32 wheel_indy_full_power = 63;

    /// The drive board's strength DIP switches 1-3, 0..7 in binary; 0 (all off)
    /// is the factory setting. Sega Rally adds 0..7 to every torque, Daytona 4
    /// times that, the Indy 500 family 0..7 to every strength (Le Mans 24 ships
    /// at 3).
    u32 wheel_drive_dip = 0;

    /// Reverses the wheel's force, for a driver that pushes right on the
    /// positive force with which DirectInput, SDL and Linux push left.
    bool wheel_ffb_invert = false;

    /// The device that plays the wheel's force, by the name the system gives
    /// it (SDL's, DirectInput's on Windows); empty: the wheel the steering is
    /// read from. A device chosen gets the forces alone, wherever the steering
    /// comes from (read from vJoy, felt on a wheel, or the other way round);
    /// while it is not connected, the wheel plays them, as with empty.
    std::string wheel_ffb_device;

    /// The joystick the steering and pedals are read from, by its label
    /// ("Name", or "Name #N" for the N-th of a name, as several devices of one
    /// base share it); empty: the first that looks like a wheel. While it is
    /// not connected, that first one is read.
    std::string wheel_device;

    /// The joystick the accelerator and the brake are read from, by label as
    /// wheel_device; empty: the wheel. A pedal whose device is not connected
    /// is not read (the keyboard or a pad stands in).
    std::string wheel_accel_device;
    std::string wheel_brake_device;

    /// A synthesised road/engine rumble: a vibration that rises with the
    /// throttle and with hard steering. Used on games without force feedback;
    /// a wheel delivering force feedback does not also rumble.
    bool wheel_rumble = true;

    /// Rumble strength, 0..100 percent.
    u32 wheel_rumble_strength = 40;

    /// An added vibration that grows with the throttle, not from the game.
    /// Off leaves only the game's impacts.
    bool wheel_rumble_engine = true;


    /// The wheel's own physical rotation range (a G-series PC wheel is ~900).
    u32 wheel_steer_degrees = 270;

    /// Total physical rotation that reaches full lock, half each side of centre.
    /// Lower is more sensitive. Clamped to 180..270.
    u32 wheel_lock_degrees = 240;

    /// Wheel travel about centre that reads as centre, in percent of its
    /// range. Most wheels want none.
    u32 wheel_steer_deadzone = 0;

    /// Cabinet controls a wheel button can be bound to. Buttons 1..4 include a
    /// driving cabinet's VR view buttons; Menu is the emulator overlay; Gear1..4
    /// and GearNeutral are H-shifter positions. Keep kCount last.
    enum class WheelRole : u32 {
        Start, Coin, Button1, Button2, Button3, Button4, GearUp, GearDown,
        Test, Service, Menu, Gear1, Gear2, Gear3, Gear4, GearNeutral, kCount
    };
    static constexpr u32 kWheelRoleCount = static_cast<u32>(WheelRole::kCount);

    /// Wheel button index per role, or -1 for unbound. The defaults suit a
    /// Logitech G-series.
    std::array<s32, kWheelRoleCount> wheel_buttons = {
        6,   // Start
        7,   // Coin
        0,   // Button1
        1,   // Button2
        2,   // Button3
        3,   // Button4
        4,   // GearUp   (right paddle)
        5,   // GearDown (left paddle)
        -1,  // Test
        -1,  // Service
        -1,  // Menu
        -1,  // Gear1
        -1,  // Gear2
        -1,  // Gear3
        -1,  // Gear4
        -1,  // GearNeutral
    };

    /// A keyboard key per role too, alongside the wheel button: its SDL scancode
    /// name ("Z", "Left Ctrl"), empty for none. A bound key leaves the role it
    /// has by default; the emulator's own keys cannot be bound.
    std::array<std::string, kWheelRoleCount> wheel_keys{};

    /// With an H shifter, holding no gear means neutral. When off, the last
    /// gear stays engaged.
    bool wheel_shifter_neutral = true;

    /// A paddle or RB/LB shift between two gears passes through neutral for
    /// this many milliseconds (0..500). 0 shifts straight through.
    u32 wheel_shift_neutral_ms = 0;

    /// Which wheel axis drives each analogue control, or -1 to auto-detect
    /// (steering is axis 0; pedals are found by which axes rest at an extreme).
    /// The GUI calibration sets these when a wheel's layout differs.
    s32 wheel_steer_axis = -1;
    s32 wheel_accel_axis = -1;
    s32 wheel_brake_axis = -1;

    /// A pedal whose axis reads high when released and low when pressed. Captured
    /// during calibration; only meaningful when the matching axis is set.
    bool wheel_accel_invert = false;
    bool wheel_brake_invert = false;

    /// A pedal that uses half of its axis: released at the centre and pressed
    /// towards the high end (the low end when inverted). Two pedals can then
    /// share one axis.
    bool wheel_accel_half = false;
    bool wheel_brake_half = false;

    // -- gamepad -----------------------------------------------------------

    /// Gamepad rumble: the game's jolts plus a buzz rising with steering. Driving games only.
    bool pad_rumble = true;

    /// Rumble strength, 0..100 percent of the pad's motor range.
    u32 pad_rumble_strength = 60;

    /// An added vibration that grows with steering angle, not from the game.
    /// Off leaves only the game's impacts.
    bool pad_rumble_cornering = true;

    /// Response of a stick's travel past its deadzone, in percent. Full
    /// deflection is always full lock; under 100 the middle of the travel
    /// does less, over 100 it does more.
    u32 pad_stick_sensitivity = 100;

    /// Stick travel about centre that reads as centre, in percent of full
    /// deflection. Raise it for a stick that no longer settles at rest.
    u32 pad_stick_deadzone = 5;

    /// The Guide button shortcuts (menu, save, load, rewind...). Off for a host
    /// that maps the hotkeys itself, such as Batocera.
    bool pad_shortcuts = true;

    /// The keyboard shortcuts. Keep kCount last.
    enum class Hotkey : u32 {
        Exit, Quit, Overlay, Fullscreen, Screenshot, Pause, QuickSave, QuickLoad,
        Fps, FastForward, Rewind, kCount
    };
    static constexpr u32 kHotkeyCount = static_cast<u32>(Hotkey::kCount);

    /// The default key for each shortcut, by SDL key name.
    static constexpr std::array<const char*, kHotkeyCount> kDefaultHotkeys = {
        "Escape", "F9", "F10", "F11", "F12", "P", "F6", "F7", "F8", "Tab", "Backspace",
    };

    /// The key bound to each shortcut, by SDL key name, or empty for none.
    std::array<std::string, kHotkeyCount> hotkeys = [] {
        std::array<std::string, kHotkeyCount> keys;
        for (u32 i = 0; i < kHotkeyCount; ++i) {
            keys[i] = kDefaultHotkeys[i];
        }
        return keys;
    }();

    [[nodiscard]] const std::string& hotkey(Hotkey h) const
    {
        return hotkeys[static_cast<usize>(h)];
    }

    /// The device path of the pad each player wants, as SDL reports it
    /// (/dev/input/eventN on Linux). Empty leaves the slot to whichever pad
    /// comes first. A front end with its own player order sets these.
    std::array<std::string, 2> pad_device;

    /// The cabinet controls a gamepad button can be bound to. Test and Service
    /// stay on the Guide chord, so they are not here. Keep kCount last.
    enum class PadRole : u32 {
        Button1, Button2, Button3, Button4, Up, Down, Left, Right,
        Start, Coin, GearUp, GearDown, kCount
    };
    static constexpr u32 kPadRoleCount = static_cast<u32>(PadRole::kCount);

    /// A binding of kPadAxisPlus + axis is that axis pushed past half travel in
    /// its positive direction (a trigger pulled, a stick right or down);
    /// kPadAxisMinus + axis is the negative direction.
    static constexpr s32 kPadAxisPlus  = 100;
    static constexpr s32 kPadAxisMinus = 200;

    /// In a layout's `axes`, an analogue role read from no axis at all: only
    /// the button in `axis_buttons` drives it (Desert Tank's accelerator on
    /// A, its triggers being the guns). -1 means the role's default axis.
    static constexpr s32 kPadAxisNone = -2;

    /// The pad's analogue controls: the aim stick (steering, bank, flight
    /// stick), the two pedals and Virtual On's right lever, in X/Y pairs for
    /// the sticks. Which game channel each feeds is the ROM's business. Keep
    /// kCount last.
    enum class PadAxisRole : u32 { AimX, AimY, Accel, Brake, LeverX, LeverY, kCount };
    static constexpr u32 kPadAxisCount = static_cast<u32>(PadAxisRole::kCount);

    /// A gamepad layout: the bindings for both players.
    struct PadLayout {
        /// The SDL_GamepadButton bound to each role, per player, or -1: South 0,
        /// East 1, West 2, North 3, Back 4, Start 6, LeftShoulder 9,
        /// RightShoulder 10, DpadUp 11, DpadDown 12, DpadLeft 13, DpadRight 14.
        std::array<std::array<s32, kPadRoleCount>, 2> buttons = {{
            // B1  B2  B3  B4  Up  Dn  Lf  Rt  Start Coin GearUp GearDown
            {  0,  1,  2,  3, 11, 12, 13, 14,  6,   4,   10,    9 },
            {  0,  1,  2,  3, 11, 12, 13, 14,  6,   4,   10,    9 },
        }};

        /// The SDL_GamepadAxis bound to each analogue role, per player, and
        /// whether it reads inverted. -1 keeps the default: aim on the left
        /// stick, accel on the right trigger, brake on the left trigger, the
        /// lever on the right stick. LeftX 0, LeftY 1, RightX 2, RightY 3,
        /// LeftTrigger 4, RightTrigger 5.
        std::array<std::array<s32, kPadAxisCount>, 2> axes = {{
            { -1, -1, -1, -1, -1, -1 },
            { -1, -1, -1, -1, -1, -1 },
        }};
        std::array<std::array<bool, kPadAxisCount>, 2> axis_invert = {{
            { false, false, false, false, false, false },
            { false, false, false, false, false, false },
        }};
        /// A binding that floors the pedal while held, or -1.
        std::array<std::array<s32, kPadAxisCount>, 2> axis_buttons = {{
            { -1, -1, -1, -1, -1, -1 },
            { -1, -1, -1, -1, -1, -1 },
        }};

        /// A keyboard key per role too, per player, alongside the button: its
        /// SDL scancode name, empty for none (see wheel_keys).
        std::array<std::array<std::string, kPadRoleCount>, 2> keys{};

        bool operator==(const PadLayout&) const = default;
    };

    /// The default layout, used by every game without its own.
    PadLayout pad;

    /// Per-game layouts, keyed by family (parent set name). Written as
    /// [family] sections at the end of the ini.
    std::map<std::string, PadLayout> pad_layouts;

    /// The layout to apply to `family` now.
    [[nodiscard]] const PadLayout& pad_layout_for(const std::string& family) const
    {
        const auto found = pad_layouts.find(family);
        return found != pad_layouts.end() ? found->second : pad;
    }

    // -- cabinet outputs ---------------------------------------------------

    /// Publish lamps and drive-board bytes over MAME's network output protocol.
    bool outputs_network = false;

    /// TCP port for the network outputs; MAME uses 8000.
    u32 outputs_network_port = 8000;

    /// TCP port serving the racing games' telemetry (src/telemetry), one JSON
    /// line a frame; 0 serves nothing.
    u32 telemetry_port = 0;

    /// HOST:PORT getting the telemetry as Forza Motorsport 7's "Data Out"
    /// datagrams (motion and dashboard programs); empty sends none.
    std::string telemetry_forza;

    /// UDP port for Supermodel's announcement of a starting game, which
    /// BackForceFeeder waits for before it connects; 8001 is Supermodel's.
    /// 0 sends none.
    u32 outputs_network_udp_port = 8001;

    /// Publish the same outputs over MAME's Windows-message protocol (Windows only).
    bool outputs_windows = false;

    // -- light-gun buttons -------------------------------------------------

    /// Actions a gun's buttons can drive. Reload doubles as Missile on titles
    /// that have one; the Hat directions are a D-pad some guns carry. kCount last.
    enum class GunRole : u32 {
        Trigger, Reload, Coin, Start, HatUp, HatDown, HatLeft, HatRight, kCount
    };
    static constexpr u32 kGunRoleCount = static_cast<u32>(GunRole::kCount);

    /// Raw evdev key code per gun role, per player, or 0 for unbound. Addressed
    /// by evdev code (not a joystick index) so bindings port across gun rules.
    /// Defaults suit a Batocera Sinden.
    std::array<std::array<u32, kGunRoleCount>, 2> gun_buttons = {{
        // Trigger, Reload,  Coin,    Start,   HatU,    HatD,    HatL,    HatR
        {0x110u,   0x111u,  0x101u,  0x102u,  0x105u,  0x106u,  0x107u,  0x108u},
        {0x110u,   0x111u,  0x101u,  0x102u,  0x105u,  0x106u,  0x107u,  0x108u},
    }};

    /// The light gun that plays player 1 / player 2, or empty for the default
    /// order (sorted by device path). Any part of the device path, ignoring
    /// case: the Raw Input path on Windows (e.g. "VID_16C0&PID_0F38&MI_00"),
    /// the evdev node (/dev/input/eventN) on Linux. On Windows a pinned mouse
    /// is used as a gun even when its product name does not say so.
    std::array<std::string, 2> gun_devices;

    // -- audio -------------------------------------------------------------

    /// Which emulation of the SCSP sound chip the Model 2A/2B/2C sound board
    /// uses: "mame" (the default) or "mednafen", the one being brought over
    /// (SCSP.md). Applies from the next game launch. A build without the
    /// requested core keeps "mame" and says so.
    std::string scsp_core = "mame";

    /// Per-game volume; off plays every game at its default level.
    bool game_volume = false;

    /// Percent per game family, keyed by parent set name; absent means 100.
    std::map<std::string, u32> game_volumes;

    /// The music board's level in percent, for the games with one.
    u32 music_volume = 100;

    /// Each platform's level in percent (Model 1, Model 2, Model 3), over the
    /// per-game volume: their sound boards do not output the same level, and
    /// the games played quieter than a front end. The defaults bring a race's
    /// crest (the 95th percentile of its 1 s peaks, measured in play for
    /// Model 1/2 and in attract for Model 3) to about 85-90 % of full scale.
    /// Model 3 stays at 100: on a cabinet its attract already reached full
    /// scale at 120 (Daytona 2 up to 119 %), louder than measured here.
    u32 model1_volume = 130;
    u32 model2_volume = 140;
    u32 model3_volume = 100;

    /// Play the rear pair of a four-speaker cabinet (Scud Race, Daytona USA 2,
    /// Sega Rally 2, The Lost World) on rear speakers, opening the output
    /// with four channels; off folds them into the front pair.
    bool surround = false;

    static constexpr u32 kDefaultGameVolume = 100;
    static constexpr u32 kMaxGameVolume     = 300;
    static constexpr u32 kMaxPlatformVolume = 400;
    static constexpr u32 kMaxMusicVolume    = 200;
    static constexpr u32 kMaxFfbStrength    = 300;

    /// The volume to apply to `family` of Model `platform` (1, 2 or 3) now:
    /// the platform's level times the game's own.
    [[nodiscard]] u32 volume_for(const std::string& family, int platform) const
    {
        u32 own = kDefaultGameVolume;
        if (game_volume) {
            const auto found = game_volumes.find(family);
            own = found != game_volumes.end() ? found->second : kDefaultGameVolume;
        }
        const u32 level = platform == 1 ? model1_volume : platform == 3 ? model3_volume : model2_volume;
        return own * level / 100;
    }

    // -- cabinet link (networking) -----------------------------------------

    /// Link this cabinet to others over the LAN. Off keeps the in-process
    /// loopback, so a lone cabinet settles as node 1 of 1. The comms board is a
    /// ring: each cabinet listens on its own address and sends to the next.
    bool link_enabled = false;

    /// This cabinet's listen address; a blank IP binds every interface.
    std::string link_local_ip;
    std::string link_subnet_mask;  ///< Informational; prefilled from the NIC.
    u32         link_port = 15112;

    /// The next cabinet in the ring (where frames are sent). Empty disables sending.
    std::string link_next_ip;
    u32         link_next_port = 15112;

    /// This cabinet's 0-based ring position, for display only; the board
    /// negotiates the real link id.
    u32 link_cabinet_index = 0;

    /// How the ring is simulated: "original", MAME's frames sent at each
    /// vertical blank over UDP; "buffered", Supermodel's simulated network
    /// board: TCP, the cabinets numbered in the ring's order, every cabinet's
    /// data exchanged at the end of each frame (comm_buffered.h).
    std::string link_mode = "original";
    /// Model 3 link: how many frames late the other cabinets' updates are read.
    /// More hides Wi-Fi jitter; each frame delays the other cars by 1/60 s.
    u32 link_delay = 6;

    // -- paths -------------------------------------------------------------

    /// Model 1 ROM archives; empty means model2_rom_dir holds them too.
    std::string model1_rom_dir;

    /// Model 2 ROM archives, and the fallback for the other two systems: a
    /// game named with no path loads <dir>/<name>.{zip,7z} from its system's
    /// folder, else from here. No default (ROMs are not app data): empty
    /// until the user sets it. The ini key `rom_dir` still reads into it.
    std::string model2_rom_dir;

    /// Model 3 ROM archives; empty means model2_rom_dir holds them too.
    std::string model3_rom_dir;

    /// Saves: per-game .nv and .eeprom images. Empty here;
    /// resolve_default_paths() fills it under the platform data directory.
    std::string nvram_dir;

    /// F12 screenshots. Empty here; defaulted like nvram_dir.
    std::string screenshot_dir;

    /// The one directory a run writes to (--write-dir), for a cabinet whose
    /// disk is behind a write filter: the settings at its root, each game's
    /// NVRAM, EEPROM, states, screenshots and texture dumps in
    /// <write_dir>/<set>, the scraped artwork in <write_dir>/cache/artwork.
    /// Relative to the executable's folder. Empty: the usual places.
    std::string write_dir;

    /// Empty means `bezels` beside the ini.
    std::string bezel_dir;

    /// Empty means `crosshairs` beside the ini.
    std::string crosshair_dir;

    /// Game-picker art/metadata cache. Always derived as `<config dir>/artwork` by
    /// resolve_default_paths(). A runtime field only, for the picker to read.
    std::string artwork_dir;

    /// Save states, `<game>.<slot>.kstate`, in `<nvram_dir>/states`; a runtime
    /// field only, not persisted.
    std::string states_dir;

    // -- library -----------------------------------------------------------

    /// Let the game picker fetch art/descriptions from ArcadeDB. Off keeps
    /// Keisho offline; the picker still lists and launches every game.
    bool scrape_artwork = true;

    // -- diagnostics -------------------------------------------------------

    bool validation = false;

    /// One of trace, debug, info, warning, error.
    std::string log_level = "info";

    bool operator==(const Config&) const = default;
};

/// The settings file in `directory`.
[[nodiscard]] std::string config_file_in(const std::string& directory);

/// Before the first run under the Keisho name, the settings sm2-emu left: where
/// `config_path` is missing, sm2-emu.ini beside it becomes it; at the platform's
/// default location (`default_location`), sm2-emu's whole folders are copied
/// into Keisho's (settings, each game's own, saves, states and screenshots),
/// their paths in the inis changed with them. The old files are left in place.
/// Returns the file to read: `config_path`, or the sm2-emu ini itself, left
/// alone, when it names a write_dir or `may_write` is off (a --write-dir: that
/// folder then takes the settings).
[[nodiscard]] std::string migrate_legacy_settings(const std::string& config_path,
                                                  bool default_location, bool may_write);

/// The default configuration path: keisho.ini in the working directory if it
/// exists, otherwise the platform's preferences directory.
[[nodiscard]] std::string default_config_path();

/// Platform data directory for saves and screenshots: Linux $XDG_DATA_HOME or
/// ~/.local/share, macOS ~/Library/Application Support, Windows %APPDATA%, each
/// with /keisho (Keisho on macOS and Windows). `config_in_cwd` returns ".".
[[nodiscard]] std::string data_directory(bool config_in_cwd);

/// Fills empty path fields; artwork_dir goes in `config_dir/artwork`.
void resolve_default_paths(Config* config, bool config_in_cwd,
                           const std::string& config_dir);

/// Read `path` into `out`, leaving unmentioned fields alone. Unknown lines go to
/// `problems` and are skipped, so a newer file still loads. False only when the
/// file exists but cannot be read.
[[nodiscard]] bool load_config(const std::string&        path,
                               Config*                   out,
                               std::vector<std::string>* problems);

/// Command-line overrides over what a file gave: each "SECTION.KEY=VALUE" (the
/// --set form linuxloader also takes). The ini here is flat, so the section is
/// ignored, except for a gamepad key, which goes to that [gamepad] or [family]
/// section; the key is matched without case. Problems are reported as a
/// file's are.
void apply_settings_overrides(const std::vector<std::string>& sets, Config* out,
                              std::vector<std::string>* problems);

/// The keys those overrides set in the ini, a gamepad's left out, for the file
/// to keep its own values when it is saved (display_mode sets fullscreen and
/// display_stretch).
[[nodiscard]] std::vector<std::string> overridden_settings(const std::vector<std::string>& sets);

/// The values of a file's settings before its first [section], by key.
[[nodiscard]] std::map<std::string, std::string> read_top_settings(const std::string& path);

/// The same, of the file save_config would write for `config`.
[[nodiscard]] std::map<std::string, std::string> written_settings(const Config& config);

/// In the file at `path`, the settings `keys` that still read as `applied` (as
/// the overrides set them) put back to `values` (the file's own before them),
/// or dropped where it had none. One changed since, in the GUI, is kept.
void restore_settings(const std::string& path, const std::vector<std::string>& keys,
                      const std::map<std::string, std::string>& applied,
                      const std::map<std::string, std::string>& values);

/// Write `config` to `path`, creating the directory if need be.
///
/// Every field is written with a comment, so the file doubles as the documentation
/// for what can be set.
[[nodiscard]] bool save_config(const std::string& path, const Config& config);

/// Parse a log level name. False on an unrecognised name, leaving the output alone.
[[nodiscard]] bool parse_log_level(const std::string& name, log::Level* out_level);

}  // namespace sm2
