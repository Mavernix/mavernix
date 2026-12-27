#pragma once

#include "mpv/render_gl.h"

#include <QString>

struct Api {
    decltype(&mpv_create) create = nullptr;
    decltype(&mpv_initialize) initialize = nullptr;
    decltype(&mpv_terminate_destroy) terminate_destroy = nullptr;
    decltype(&mpv_set_option_string) set_option_string = nullptr;
    decltype(&mpv_command) command = nullptr;
    decltype(&mpv_command_async) command_async = nullptr;
    decltype(&mpv_set_property_string) set_property_string = nullptr;
    decltype(&mpv_set_property_async) set_property_async = nullptr;
    decltype(&mpv_get_property_string) get_property_string = nullptr;
    decltype(&mpv_observe_property) observe_property = nullptr;
    decltype(&mpv_wait_event) wait_event = nullptr;
    decltype(&mpv_set_wakeup_callback) set_wakeup_callback = nullptr;
    decltype(&mpv_free) free = nullptr;
    decltype(&mpv_error_string) error_string = nullptr;
    decltype(&mpv_client_api_version) client_api_version = nullptr;
    decltype(&mpv_render_context_create) render_create = nullptr;
    decltype(&mpv_render_context_render) render = nullptr;
    decltype(&mpv_render_context_set_update_callback) render_set_update_callback = nullptr;
    decltype(&mpv_render_context_update) render_update = nullptr;
    decltype(&mpv_render_context_free) render_free = nullptr;
    bool loaded = false;
    QString error;
};

Api &mpvApi();
