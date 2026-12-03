// process, strings, schema and node plumbing that every other file leans on.

#include "nopeui_c_internal.h"
#include "platform_text.h"

using namespace nopeui_c_detail;

extern "C" {

const char* nopeui_last_error(void) {
    return g_error.c_str();
}

void nopeui_abi_version(int32_t* major, int32_t* minor) {
    if (major != nullptr) {
        *major = NOPEUI_C_ABI_MAJOR;
    }
    if (minor != nullptr) {
        *minor = NOPEUI_C_ABI_MINOR;
    }
}

nopeui_str nopeui_str_from_utf16(const nopeui_char16* text) {
    nopeui_str result{};
    result.data = text;
    if (text != nullptr) {
        result.size = std::wcslen(reinterpret_cast<const wchar_t*>(text));
    }
    return result;
}

nopeui_result nopeui_str_copy(nopeui_str source, nopeui_str* copy) {
    if (copy == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "copy must not be null");
    }
    *copy = nopeui_str{};
    if (source.size == 0 || source.data == nullptr) {
        return Succeed();
    }
    auto* buffer = new (std::nothrow) nopeui_char16[source.size];
    if (buffer == nullptr) {
        return Fail(NOPEUI_ERROR_OUT_OF_MEMORY, "cannot allocate the copy");
    }
    std::memcpy(buffer, source.data, source.size * sizeof(nopeui_char16));
    {
        const std::lock_guard<std::mutex> lock(g_copies_mutex);
        g_copies.emplace(buffer, source.size);
    }
    copy->data = buffer;
    copy->size = source.size;
    return Succeed();
}

void nopeui_str_free(nopeui_str* value) {
    if (value == nullptr || value->data == nullptr) {
        return;
    }
    const nopeui_char16* data = value->data;
    {
        const std::lock_guard<std::mutex> lock(g_copies_mutex);
        if (g_copies.erase(data) == 0) {
            return;
        }
    }
    delete[] data;
    value->data = nullptr;
    value->size = 0;
}

nopeui_result nopeui_schema_json(nopeui_str* json) {
    if (json == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "output must not be null");
    }
    *json = nopeui_str{};
    const std::wstring text = SchemaJson();
    auto* buffer = new (std::nothrow) nopeui_char16[text.size()];
    if (buffer == nullptr) {
        return Fail(NOPEUI_ERROR_OUT_OF_MEMORY, "cannot allocate the schema");
    }
    std::memcpy(buffer, text.data(), text.size() * sizeof(nopeui_char16));
    {
        const std::lock_guard<std::mutex> lock(g_copies_mutex);
        g_copies.emplace(buffer, text.size());
    }
    json->data = buffer;
    json->size = text.size();
    return Succeed();
}

nopeui_result nopeui_init(const nopeui_init_desc* desc) {
    if (desc != nullptr && desc->size < sizeof(std::uint32_t)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "init descriptor is too small");
    }
    if (g_initialized) {
        return Succeed();
    }
    const nopeui_platform* requested = nullptr;
    if (desc != nullptr) {
        requested = ReadField<const nopeui_platform*>(
            desc, desc->size, offsetof(nopeui_init_desc, platform), nullptr);
    }
    if (requested != nullptr) {
        const nopeui_result accepted = nopeui_platform_set(requested, nullptr);
        if (accepted != NOPEUI_OK) {
            return accepted;
        }
    }
    if (g_platform == nullptr) {
        g_platform = nopeui::abi::BuiltinOffscreenPlatform();
    }
    g_initialized = true;
    return Succeed();
}

nopeui_result nopeui_platform_set(const nopeui_platform* platform,
                                  const nopeui_host* host) {
    if (platform == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "platform must not be null");
    }
    if (platform->size < sizeof(nopeui_platform)) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "platform packet is too small");
    }
    const std::uint32_t required = NOPEUI_PLATFORM_VERSION;
    if ((platform->version >> 16) != (required >> 16)) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "platform ABI major version differs");
    }
    if (platform->surface == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "a backend must offer surfaces");
    }
    g_platform = platform;
    // A package that brings its own text stack now also paints through it.
    nopeui::abi::UsePlatformText(platform);
    static_cast<void>(host);
    return Succeed();
}

const nopeui_platform* nopeui_platform_current(void) {
    return g_platform;
}

const nopeui_platform* nopeui_platform_builtin(nopeui_str name) {
    const std::wstring key = Widen(name);
    if (key == L"offscreen") {
        return nopeui::abi::BuiltinOffscreenPlatform();
    }
    if (key == L"win32") {
        return nopeui::abi::BuiltinWin32Platform();
    }
    return nullptr;
}

void nopeui_shutdown(void) {
    nopeui::abi::ClearPlatformText();
    g_subscriptions.clear();
    g_dialogs.clear();
    g_borrowed.clear();
    g_platform = nullptr;
    g_initialized = false;
}

nopeui_result nopeui_post(nopeui_task_fn task, void* user) {
    if (task == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "task must not be null");
    }
    // The offscreen backend has no loop, so work runs straight away.
    task(user);
    return Succeed();
}


}  // extern "C"
