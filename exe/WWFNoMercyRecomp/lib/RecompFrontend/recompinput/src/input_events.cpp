#include <filesystem>
#include <list>
#include <unordered_map>
#include "recompinput/recompinput.h"
#include "recompinput/input_binding.h"
#include "recompinput/input_events.h"
#include "recompinput/profiles.h"
#include "recompinput/players.h"
#include "recompinput/host.h"
#include "ultramodern/ultramodern.hpp"

static struct {
    std::list<std::filesystem::path> files_dropped;
} DropState;

namespace recompinput {

void queue_if_enabled(SDL_Event* event) {
    (void)event;     // (nothing listens: the settings screens that did are gone)
}

// Controllers plugged in while in single player mode will create profiles after switching to multiplayer.
static std::unordered_map<uint64_t, ControllerGUID> deferred_controller_profiles;

static int get_or_create_controller_profile_index(ControllerGUID guid) {
    std::string default_profile_key = profiles::get_string_from_controller_guid(guid);
    int profile_index = profiles::get_input_profile_by_key(default_profile_key);
    if (profile_index < 0) {
        profile_index = profiles::add_input_profile(default_profile_key, "Controller", InputDevice::Controller, false);
        profiles::reset_profile_bindings(profile_index, InputDevice::Controller);
    }
    return profile_index;
}

void purge_deferred_controller_profiles() {
    for (auto &guid_pair : deferred_controller_profiles) {
        int profile_index = get_or_create_controller_profile_index(guid_pair.second);
        profiles::add_controller(guid_pair.second, profile_index);
    }
    deferred_controller_profiles.clear();
}

bool sdl_event_filter(void* userdata, SDL_Event* event) {
    // [arcade 2026-12-01] A scripted run (input_state.h) takes nothing from the PC: its keyboard and mouse aren't read and
    // its controllers aren't opened (so they send nothing); only the script's virtual pads are.
    if (scripted_input()) {
        switch (event->type) {
        case SDL_EventType::SDL_KEYDOWN: case SDL_EventType::SDL_KEYUP:
        case SDL_EventType::SDL_TEXTINPUT: case SDL_EventType::SDL_TEXTEDITING:
        case SDL_EventType::SDL_MOUSEMOTION: case SDL_EventType::SDL_MOUSEWHEEL:
        case SDL_EventType::SDL_MOUSEBUTTONDOWN: case SDL_EventType::SDL_MOUSEBUTTONUP:
            return false;
        case SDL_EventType::SDL_CONTROLLERDEVICEADDED:
            if (!is_scripted_device(event->cdevice.which)) {
                printf("Controller not opened (a scripted run): %d\n", event->cdevice.which);
                return false;
            }
            break;
        default:
            break;
        }
    }
    switch (event->type) {
    case SDL_EventType::SDL_KEYDOWN:
    {
        SDL_KeyboardEvent* keyevent = &event->key;

        // Skip repeated events when not in the menu
        if (event->key.repeat) {
            break;
        }

        if ((keyevent->keysym.scancode == SDL_Scancode::SDL_SCANCODE_RETURN && (keyevent->keysym.mod & SDL_Keymod::KMOD_ALT)) ||
            keyevent->keysym.scancode == SDL_Scancode::SDL_SCANCODE_F11
            ) {
            host::toggle_fullscreen();
        }
        if (binding::is_binding()) {
            if (keyevent->keysym.scancode == SDL_Scancode::SDL_SCANCODE_ESCAPE) {
                binding::stop_scanning();
            }
            else if (binding::get_scanning_device() == InputDevice::Keyboard) {
                binding::set_scanned_input({ InputType::Keyboard, keyevent->keysym.scancode });
            }
        }
        else {
            if (!should_override_keystate(keyevent->keysym.scancode, static_cast<SDL_Keymod>(keyevent->keysym.mod))) {
                queue_if_enabled(event);
            }
        }
    }
    break;
    case SDL_EventType::SDL_CONTROLLERDEVICEADDED:
    {
        SDL_ControllerDeviceEvent* controller_event = &event->cdevice;
        SDL_GameController* controller = SDL_GameControllerOpen(controller_event->which);
        printf("Controller added: %d\n", controller_event->which);
        if (controller == nullptr) {
            break;
        }
        if (recompinput::is_duplicate_physical_controller(controller)) {
            SDL_Joystick* dup_joy = SDL_GameControllerGetJoystick(controller);
            printf("  Skipping duplicate physical controller (VID=%04X PID=%04X)\n",
                   dup_joy ? SDL_JoystickGetVendor(dup_joy) : 0,
                   dup_joy ? SDL_JoystickGetProduct(dup_joy) : 0);
            SDL_GameControllerClose(controller);
            break;
        }
        printf("  Instance ID: %d\n", SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)));
        // [arcade privacy 2026-11-23] no device path in the log: it names this PC's own device instance
        recompinput::add_controller_state(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)), controller);

        if (SDL_GameControllerHasSensor(controller, SDL_SensorType::SDL_SENSOR_GYRO) && SDL_GameControllerHasSensor(controller, SDL_SensorType::SDL_SENSOR_ACCEL)) {
            SDL_GameControllerSetSensorEnabled(controller, SDL_SensorType::SDL_SENSOR_GYRO, SDL_TRUE);
            SDL_GameControllerSetSensorEnabled(controller, SDL_SensorType::SDL_SENSOR_ACCEL, SDL_TRUE);
        }

        ControllerGUID guid = profiles::get_guid_from_sdl_controller(controller);
        if (profiles::get_controller_by_guid(guid) < 0) {
            if (players::is_single_player_mode()) {
                deferred_controller_profiles[guid.hash] = guid;
            } else {
                int profile_index = get_or_create_controller_profile_index(guid);
                profiles::add_controller(guid, profile_index);
            }
        }

        // [wcw fix] Plug-and-play multiplayer: claim a player slot for the new pad (no-op in
        // single-player mode or during manual assignment). Runs after the profile registration
        // above so the pad's per-GUID profile resolves.
        players::auto_assign_controller(controller);
    }
    break;
    case SDL_EventType::SDL_CONTROLLERDEVICEREMOVED:
    {
        SDL_ControllerDeviceEvent* controller_event = &event->cdevice;
        printf("Controller removed: %d\n", controller_event->which);
        // [wcw fix] Clear the pad from any player slot before its state (and the underlying
        // SDL_GameController) is destroyed, so the slot doesn't keep a dangling pointer.
        SDL_GameController* controller = recompinput::get_controller_from_joystick_id(controller_event->which);
        players::handle_controller_removed(controller);
        recompinput::remove_controller_state(controller_event->which);
        if (controller != nullptr) {
            SDL_GameControllerClose(controller);
        }
    }
    break;
    case SDL_EventType::SDL_QUIT: {
        if (!ultramodern::is_game_started()) {
            ultramodern::quit();
            return true;
        }

        ultramodern::quit();     // (the window closed: the game too, and its saves flushed)
        return true;
    }
    case SDL_EventType::SDL_MOUSEBUTTONDOWN:
    {
        if (event->button.button == SDL_BUTTON_LEFT &&
            event->button.clicks == 2 &&
            !binding::is_binding() &&
            !recompinput::mouse_capture_requested() &&
            SDL_GetRelativeMouseMode() == SDL_FALSE) {
            host::toggle_fullscreen();
        }
    }
    queue_if_enabled(event);
    break;
    case SDL_EventType::SDL_MOUSEWHEEL:
    {
        SDL_MouseWheelEvent* wheel_event = &event->wheel;
        recompinput::add_mouse_wheel_delta(wheel_event->y * (wheel_event->direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1));
    }
    queue_if_enabled(event);
    break;
    case SDL_EventType::SDL_CONTROLLERBUTTONDOWN:
        if (binding::is_binding() && binding::is_controller_being_bound(event->cbutton.which)) {
            // TODO: Needs the controller profile index.
            auto menuToggleBinding0 = profiles::get_input_binding(0, GameInput::TOGGLE_MENU, 0);
            auto menuToggleBinding1 = profiles::get_input_binding(0, GameInput::TOGGLE_MENU, 1);
            // note - magic number: 0 is InputType::None
            if ((menuToggleBinding0.input_type != InputType::None && event->cbutton.button == menuToggleBinding0.input_id) ||
                (menuToggleBinding1.input_type != InputType::None && event->cbutton.button == menuToggleBinding1.input_id)) {
                binding::stop_scanning();
            }
            else if (binding::get_scanning_device() == InputDevice::Controller) {
                SDL_ControllerButtonEvent* button_event = &event->cbutton;
                GameInput scanning_game_input = binding::get_scanning_game_input();
                if ((scanning_game_input == GameInput::TOGGLE_MENU ||
                    scanning_game_input == GameInput::ACCEPT_MENU ||
                    scanning_game_input == GameInput::APPLY_MENU) && (
                    button_event->button == SDL_GameControllerButton::SDL_CONTROLLER_BUTTON_DPAD_UP ||
                    button_event->button == SDL_GameControllerButton::SDL_CONTROLLER_BUTTON_DPAD_DOWN ||
                    button_event->button == SDL_GameControllerButton::SDL_CONTROLLER_BUTTON_DPAD_LEFT ||
                    button_event->button == SDL_GameControllerButton::SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) {
                    break;
                }

                binding::set_scanned_input({ InputType::ControllerDigital, button_event->button });
            }
        }
        else {
            queue_if_enabled(event);
        }
        break;
    case SDL_EventType::SDL_CONTROLLERAXISMOTION:
        if (binding::is_controller_being_bound(event->caxis.which)) {
            GameInput scanning_game_input = binding::get_scanning_game_input();
            if (scanning_game_input == GameInput::TOGGLE_MENU ||
                scanning_game_input == GameInput::ACCEPT_MENU ||
                scanning_game_input == GameInput::APPLY_MENU) {
                break;
            }

            SDL_ControllerAxisEvent* axis_event = &event->caxis;
            float axis_value = axis_event->value * (1/32768.0f);
            if (axis_value > recompinput::axis_digital_threshold) {
                SDL_Event set_stick_return_event;
                set_stick_return_event.type = SDL_USEREVENT;
                set_stick_return_event.user.code = axis_event->axis;
                set_stick_return_event.user.data1 = nullptr;
                set_stick_return_event.user.data2 = nullptr;

                binding::set_scanned_input({ InputType::ControllerAnalog, axis_event->axis + 1 });
            }
            else if (axis_value < -recompinput::axis_digital_threshold) {
                SDL_Event set_stick_return_event;
                set_stick_return_event.type = SDL_USEREVENT;
                set_stick_return_event.user.code = axis_event->axis;
                set_stick_return_event.user.data1 = nullptr;
                set_stick_return_event.user.data2 = nullptr;

                binding::set_scanned_input({ InputType::ControllerAnalog, -axis_event->axis - 1 });
            }
        }
        else {
            queue_if_enabled(event);
        }
        break;
    case SDL_EventType::SDL_CONTROLLERSENSORUPDATE:
        if (event->csensor.sensor == SDL_SensorType::SDL_SENSOR_ACCEL) {
            // Convert acceleration to g's.
            float x = event->csensor.data[0] / SDL_STANDARD_GRAVITY;
            float y = event->csensor.data[1] / SDL_STANDARD_GRAVITY;
            float z = event->csensor.data[2] / SDL_STANDARD_GRAVITY;
            ControllerState& state = recompinput::get_controller_state(event->csensor.which);
            state.latest_accelerometer[0] = x;
            state.latest_accelerometer[1] = y;
            state.latest_accelerometer[2] = z;
        }
        else if (event->csensor.sensor == SDL_SensorType::SDL_SENSOR_GYRO) {
            // constexpr float gyro_threshold = 0.05f;
            // Convert rotational velocity to degrees per second.
            constexpr float rad_to_deg = 180.0f / M_PI;
            float x = event->csensor.data[0] * rad_to_deg;
            float y = event->csensor.data[1] * rad_to_deg;
            float z = event->csensor.data[2] * rad_to_deg;
            ControllerState& state = recompinput::get_controller_state(event->csensor.which);
            uint64_t cur_timestamp = event->csensor.timestamp;
            uint32_t delta_ms = cur_timestamp - state.prev_gyro_timestamp;
            state.motion.ProcessMotion(x, y, z, state.latest_accelerometer[0], state.latest_accelerometer[1], state.latest_accelerometer[2], delta_ms * 0.001f);
            state.prev_gyro_timestamp = cur_timestamp;

            float rot_x = 0.0f;
            float rot_y = 0.0f;
            state.motion.GetPlayerSpaceGyro(rot_x, rot_y);
            recompinput::add_rotation_deltas(event->csensor.which, rot_x, rot_y);
        }
        break;
    case SDL_EventType::SDL_MOUSEMOTION:
        if (!recompinput::game_input_disabled()) {
            SDL_MouseMotionEvent* motion_event = &event->motion;
            recompinput::add_mouse_deltas(motion_event->xrel, motion_event->yrel);
        }
        queue_if_enabled(event);
        break;
    case SDL_EventType::SDL_DROPBEGIN:
        DropState.files_dropped.clear();
        break;
    case SDL_EventType::SDL_DROPFILE:
        DropState.files_dropped.emplace_back(std::filesystem::path(std::u8string_view((const char8_t*)(event->drop.file))));
        SDL_free(event->drop.file);
        break;
    case SDL_EventType::SDL_DROPCOMPLETE:
        DropState.files_dropped.clear();
        break;
    case SDL_EventType::SDL_CONTROLLERBUTTONUP:
        // Always queue button up events to avoid missing them during binding.
        break;
    default:
        queue_if_enabled(event);
        break;
    }
    playerassignment::process_sdl_event(event);
    return false;
}

void handle_events() {
    SDL_Event cur_event;
    static bool started = false;
    static bool exited = false;
    while (SDL_PollEvent(&cur_event) && !exited) {
        exited = sdl_event_filter(nullptr, &cur_event);

        bool has_mouse_sensitivity = host::mouse_sensitivity() != 0;

        // Lock the cursor if all three conditions are true: mouse aiming is enabled, game input is not disabled, and the game has been started. 
        // [wcw freecam] A mod can also ask for the cursor lock (mouse-driven camera).
        bool cursor_locked = ((has_mouse_sensitivity && host::mouse_sensitivity() != 0) || recompinput::mouse_capture_requested()) && !recompinput::game_input_disabled() && ultramodern::is_game_started();

        // Hide the cursor based on its enable state, but override visibility to false if the cursor is locked.
        bool cursor_visible = false;
        // (Standalone: no menus to point at, so no mouse cursor over the game.)
        if (cursor_locked) {
            cursor_visible = false;
        }

        SDL_ShowCursor(cursor_visible ? SDL_ENABLE : SDL_DISABLE);
        SDL_SetRelativeMouseMode(cursor_locked ? SDL_TRUE : SDL_FALSE);
    }

    binding::stop_skipping_events();

    if (!started && ultramodern::is_game_started()) {
        started = true;
    }
}

}
