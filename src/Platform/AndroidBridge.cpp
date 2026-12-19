#include "Platform/AndroidBridge.hpp"
#include "Core/Log.hpp"
#include "Core/Paths.hpp"
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_system.h>
#include <nlohmann/json.hpp>
#if defined(__ANDROID__)
#include <jni.h>
#endif
#include <array>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
namespace emerald::platform {
namespace {
std::string_view bridge_action_name(BridgeAction action) {
  switch (action) {
  case BridgeAction::Play:
    return "play";
  case BridgeAction::OpenContainer:
    return "open";
  case BridgeAction::OpenSettings:
    return "settings";
  case BridgeAction::SwitchProton:
    return "switch_proton";
  case BridgeAction::InstallDriver:
    return "install_driver";
  case BridgeAction::SetAudioBackend:
    return "set_audio_backend";
  }
  return "play";
}
} // namespace

#if !defined(__ANDROID__)
bool android_bridge_start(const std::filesystem::path &instance_path,
                          BridgeAction action,
                          const std::vector<std::string> &extra_args) {
  (void)instance_path;
  (void)action;
  (void)extra_args;
  return false;
}

bool android_open_directory(const std::filesystem::path &path) {
  (void)path;
  return false;
}

void android_prepare_runtime_files() {}
std::uint32_t deeplink_event_type() { return 0; }
void queue_deeplink(std::string_view) {}
std::vector<std::string> take_deeplinks() { return {}; }
bool android_pick_folder() { return false; }
std::optional<std::string> take_folder_pick() { return std::nullopt; }
std::optional<std::vector<std::uint8_t>> read_uri_bytes(std::string_view uri) {
  std::ifstream input(std::filesystem::path(std::string(uri)), std::ios::binary);
  if (!input.is_open()) {
    return std::nullopt;
  }
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(input),
                                   std::istreambuf_iterator<char>());
}
#else
bool android_bridge_start(const std::filesystem::path &instance_path,
                          BridgeAction action,
                          const std::vector<std::string> &extra_args) {
  JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
  if (env == nullptr) {
    core::error("android: no JNI environment");
    return false;
  }
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (activity == nullptr) {
    core::error("android: no activity");
    return false;
  }
  jclass intent_class = env->FindClass("android/content/Intent");
  if (intent_class == nullptr) {
    core::error("android: Intent class not found");
    env->ExceptionClear();
    return false;
  }
  jclass bridge_class = env->FindClass("dev/lcehub/emerald/LauncherBridgeActivity");
  if (bridge_class == nullptr) {
    core::error("android: LauncherBridgeActivity not found");
    env->ExceptionClear();
    env->DeleteLocalRef(intent_class);
    return false;
  }
  jmethodID constructor =
      env->GetMethodID(intent_class, "<init>",
                       "(Landroid/content/Context;Ljava/lang/Class;)V");
  if (constructor == nullptr) {
    core::error("android: Intent constructor not found");
    env->ExceptionClear();
    env->DeleteLocalRef(bridge_class);
    env->DeleteLocalRef(intent_class);
    return false;
  }
  jmethodID put_extra = env->GetMethodID(
      intent_class, "putExtra",
      "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;");
  jmethodID add_flags =
      env->GetMethodID(intent_class, "addFlags", "(I)Landroid/content/Intent;");
  jobject intent =
      env->NewObject(intent_class, constructor, activity, bridge_class);
  env->DeleteLocalRef(bridge_class);
  env->DeleteLocalRef(intent_class);
  if (intent == nullptr) {
    core::error("android: failed to create launch intent");
    env->ExceptionClear();
    return false;
  }
  const std::array<std::pair<std::string, std::string>, 3> extras = {
      {{"launcher_action", std::string(bridge_action_name(action))},
       {"instance_path", instance_path.string()},
       {"extra_args", nlohmann::json(extra_args).dump()}}};
  for (const auto &extra : extras) {
    jstring key = env->NewStringUTF(extra.first.c_str());
    jstring value = env->NewStringUTF(extra.second.c_str());
    env->CallObjectMethod(intent, put_extra, key, value);
    env->DeleteLocalRef(key);
    env->DeleteLocalRef(value);
  }
  env->CallObjectMethod(intent, add_flags, static_cast<jint>(0x10000000));
  jmethodID start_activity = env->GetMethodID(
      env->GetObjectClass(activity), "startActivity",
      "(Landroid/content/Intent;)V");
  env->CallVoidMethod(activity, start_activity, intent);
  env->DeleteLocalRef(intent);
  if (env->ExceptionCheck()) {
    core::error("android: failed to start bridge activity");
    env->ExceptionDescribe();
    env->ExceptionClear();
    return false;
  }
  return true;
}

bool android_open_directory(const std::filesystem::path &path) {
  JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
  if (env == nullptr) {
    core::error("android: no JNI environment");
    return false;
  }
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (activity == nullptr) {
    core::error("android: no activity");
    return false;
  }
  jclass files_class = env->FindClass("com/emerald/legacy/LauncherFiles");
  if (files_class == nullptr) {
    core::error("android: LauncherFiles class not found");
    env->ExceptionClear();
    return false;
  }
  jmethodID open_directory = env->GetStaticMethodID(
      files_class, "openDirectory", "(Landroid/app/Activity;Ljava/lang/String;)Z");
  if (open_directory == nullptr) {
    core::error("android: LauncherFiles.openDirectory not found");
    env->ExceptionClear();
    env->DeleteLocalRef(files_class);
    return false;
  }
  jstring path_value =
      env->NewStringUTF(path.lexically_normal().string().c_str());
  if (path_value == nullptr) {
    core::error("android: directory path could not be created");
    env->ExceptionClear();
    env->DeleteLocalRef(files_class);
    return false;
  }
  jboolean result = env->CallStaticBooleanMethod(files_class, open_directory,
                                                  activity, path_value);
  bool exception = env->ExceptionCheck();
  if (exception) {
    env->ExceptionDescribe();
    env->ExceptionClear();
  }
  env->DeleteLocalRef(path_value);
  env->DeleteLocalRef(files_class);
  if (exception) {
    core::error("android: DocumentsUI could not be started");
    return false;
  }
  if (result != JNI_TRUE) {
    core::error("android: DocumentsUI could not be started");
    return false;
  }
  return true;
}

void android_prepare_runtime_files() {
  const std::array<std::string, 1> asset_files = {"cacert.pem"};
  for (const std::string &name : asset_files) {
    const std::filesystem::path target =
        core::app_data_dir() / name;
    std::error_code error;
    if (std::filesystem::exists(target, error) &&
        std::filesystem::file_size(target, error) > 0) {
      continue;
    }
    SDL_IOStream *stream = SDL_IOFromFile(name.c_str(), "rb");
    if (stream == nullptr) {
      continue;
    }
    std::filesystem::create_directories(target.parent_path(), error);
    std::FILE *file = std::fopen(target.string().c_str(), "wb");
    if (file == nullptr) {
      SDL_CloseIO(stream);
      continue;
    }
    std::array<unsigned char, 65536> buffer{};
    for (;;) {
      const std::size_t read = SDL_ReadIO(stream, buffer.data(), buffer.size());
      if (read == 0) {
        break;
      }
      std::fwrite(buffer.data(), 1, read, file);
    }
    std::fclose(file);
    SDL_CloseIO(stream);
    core::info("android: extracted " + name);
  }
}

namespace {
std::mutex deeplink_mutex;
std::vector<std::string> pending_deeplinks;
} // namespace

std::uint32_t deeplink_event_type() {
  static const std::uint32_t type = SDL_RegisterEvents(1);
  return type;
}

void queue_deeplink(std::string_view url) {
  if (url.empty()) {
    return;
  }
  {
    std::lock_guard<std::mutex> lock(deeplink_mutex);
    pending_deeplinks.emplace_back(url);
  }
  SDL_Event event{};
  event.type = deeplink_event_type();
  if (event.type != 0xFFFFFFFFu) {
    SDL_PushEvent(&event);
  }
}

std::vector<std::string> take_deeplinks() {
  std::lock_guard<std::mutex> lock(deeplink_mutex);
  std::vector<std::string> urls;
  urls.swap(pending_deeplinks);
  return urls;
}

namespace {
std::mutex folder_pick_mutex;
std::optional<std::string> pending_folder_pick;
}

void queue_folder_pick(std::string path) {
  if (path.empty()) {
    return;
  }
  {
    std::lock_guard<std::mutex> lock(folder_pick_mutex);
    pending_folder_pick = std::move(path);
  }
  SDL_Event event{};
  event.type = deeplink_event_type();
  if (event.type != 0xFFFFFFFFu) {
    SDL_PushEvent(&event);
  }
}

std::optional<std::string> take_folder_pick() {
  std::lock_guard<std::mutex> lock(folder_pick_mutex);
  std::optional<std::string> path = std::move(pending_folder_pick);
  pending_folder_pick.reset();
  return path;
}

bool android_pick_folder() {
  JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
  if (env == nullptr) {
    core::error("android: no JNI environment");
    return false;
  }
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (activity == nullptr) {
    core::error("android: no activity");
    return false;
  }
  jclass activity_class = env->GetObjectClass(activity);
  jmethodID pick_folder = env->GetMethodID(activity_class, "launchFolderPicker", "()V");
  if (pick_folder == nullptr) {
    core::error("android: launchFolderPicker not found");
    env->ExceptionClear();
    env->DeleteLocalRef(activity_class);
    env->DeleteLocalRef(activity);
    return false;
  }
  env->CallVoidMethod(activity, pick_folder);
  const bool exception = env->ExceptionCheck();
  if (exception) {
    env->ExceptionDescribe();
    env->ExceptionClear();
  }
  env->DeleteLocalRef(activity_class);
  env->DeleteLocalRef(activity);
  return !exception;
}

std::optional<std::vector<std::uint8_t>> read_uri_bytes(std::string_view uri) {
  const std::string value(uri);
  if (value.rfind("content://", 0) != 0) {
    std::ifstream input(std::filesystem::path(value), std::ios::binary);
    if (!input.is_open()) {
      return std::nullopt;
    }
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(input),
                                     std::istreambuf_iterator<char>());
  }

  JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (env == nullptr || activity == nullptr) {
    return std::nullopt;
  }

  jclass uri_class = env->FindClass("android/net/Uri");
  jmethodID parse = env->GetStaticMethodID(
      uri_class, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
  jstring juri_str = env->NewStringUTF(value.c_str());
  jobject juri = env->CallStaticObjectMethod(uri_class, parse, juri_str);
  env->DeleteLocalRef(juri_str);
  env->DeleteLocalRef(uri_class);
  if (juri == nullptr || env->ExceptionCheck()) {
    env->ExceptionClear();
    if (juri != nullptr) env->DeleteLocalRef(juri);
    env->DeleteLocalRef(activity);
    return std::nullopt;
  }

  jclass activity_class = env->GetObjectClass(activity);
  jmethodID get_content_resolver = env->GetMethodID(
      activity_class, "getContentResolver", "()Landroid/content/ContentResolver;"); //neo: someone send help i hate jni so much
  env->DeleteLocalRef(activity_class);
  jobject resolver = env->CallObjectMethod(activity, get_content_resolver);
  env->DeleteLocalRef(activity);
  if (resolver == nullptr || env->ExceptionCheck()) {
    env->ExceptionClear();
    if (resolver != nullptr) env->DeleteLocalRef(resolver);
    env->DeleteLocalRef(juri);
    return std::nullopt;
  }

  jclass resolver_class = env->GetObjectClass(resolver);
  jmethodID open_input_stream = env->GetMethodID(
      resolver_class, "openInputStream", "(Landroid/net/Uri;)Ljava/io/InputStream;");
  env->DeleteLocalRef(resolver_class);
  jobject stream = env->CallObjectMethod(resolver, open_input_stream, juri);
  env->DeleteLocalRef(resolver);
  env->DeleteLocalRef(juri);
  if (stream == nullptr || env->ExceptionCheck()) {
    env->ExceptionClear();
    if (stream != nullptr) env->DeleteLocalRef(stream);
    return std::nullopt;
  }

  jclass stream_class = env->GetObjectClass(stream);
  jmethodID read_method = env->GetMethodID(stream_class, "read", "([B)I");
  jmethodID close_method = env->GetMethodID(stream_class, "close", "()V");
  env->DeleteLocalRef(stream_class);
  std::vector<std::uint8_t> bytes;
  jbyteArray buffer = env->NewByteArray(16384);
  while (true) {
    jint read = env->CallIntMethod(stream, read_method, buffer);
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      bytes.clear();
      break;
    }
    if (read <= 0) {
      break;
    }
    jbyte *data = env->GetByteArrayElements(buffer, nullptr);
    bytes.insert(bytes.end(), data, data + read);
    env->ReleaseByteArrayElements(buffer, data, JNI_ABORT);
  }
  env->DeleteLocalRef(buffer);
  env->CallVoidMethod(stream, close_method);
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
  }
  env->DeleteLocalRef(stream);
  if (bytes.empty()) {
    return std::nullopt;
  }
  return bytes;
}
#endif

std::optional<std::filesystem::path> materialize_uri_to_temp_file(
    std::string_view uri, const std::filesystem::path &temp_dir,
    std::string_view filename_hint) {
  const std::string value(uri);
  if (value.rfind("content://", 0) != 0) {
    return std::filesystem::path(value);
  }
  auto bytes = read_uri_bytes(value);
  if (!bytes.has_value()) {
    return std::nullopt;
  }
  std::error_code ec;
  std::filesystem::create_directories(temp_dir, ec);
  const std::string name = filename_hint.empty() ? std::string("import.bin")
                                                  : std::string(filename_hint);
  const auto out = temp_dir / name;
  std::ofstream output(out, std::ios::binary | std::ios::trunc);
  if (!output) {
    return std::nullopt;
  }
  if (!bytes->empty()) {
    output.write(reinterpret_cast<const char *>(bytes->data()),
                 static_cast<std::streamsize>(bytes->size()));
  }
  if (!output) {
    return std::nullopt;
  }
  return out;
}
} // namespace emerald::platform

#if defined(__ANDROID__)
extern "C" JNIEXPORT void JNICALL
Java_com_emerald_legacy_MainActivity_nativeHandleDeeplink(JNIEnv *env, jobject,
                                                          jstring url) {
  if (url == nullptr) {
    return;
  }
  const char *chars = env->GetStringUTFChars(url, nullptr);
  if (chars == nullptr) {
    return;
  }
  const std::string value(chars);
  env->ReleaseStringUTFChars(url, chars);
  emerald::core::info("android: got deeplink: " + value);
  emerald::platform::queue_deeplink(value);
}

extern "C" JNIEXPORT void JNICALL
Java_com_emerald_legacy_MainActivity_nativeHandleFolderPick(JNIEnv *env, jobject,
                                                            jstring path) {
  if (path == nullptr) {
    return;
  }
  const char *chars = env->GetStringUTFChars(path, nullptr);
  if (chars == nullptr) {
    return;
  }
  const std::string value(chars);
  env->ReleaseStringUTFChars(path, chars);
  emerald::core::info("android: got folder pick: " + value);
  emerald::platform::queue_folder_pick(value);
}
#endif
