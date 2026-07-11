#include "export_log.h"

#include <fstream>

#if defined(PLATFORM_ANDROID)
#include "raymob.h"   // AttachCurrentThread / GetNativeLoaderInstance / DetachCurrentThread (+ jni.h)
#else
#include <filesystem>
#include <system_error>

// Desktop-only: the fixed, predictable folder exports land in (relative to the CWD == repo root,
// exactly like the "data/" save dir). Created on demand. The repo .gitignore already ignores it.
static constexpr const char* EXPORT_DIR = "exports";
#endif

// Read the verbatim (unparsed) text of physical line `lineIndex` from `path`. Empty on failure or
// out-of-range. Mirrors the getline-seek in game_log.cpp's loadGameRecord; binary mode preserves the
// exact bytes so the export is a faithful copy of the store line.
static std::string readRawLine(const char* path, long lineIndex) {
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs) return {};
    std::string line;
    long idx = 0;
    while (std::getline(ifs, line)) {
        if (idx == lineIndex) return line;
        ++idx;
    }
    return {};
}

#if defined(PLATFORM_ANDROID)
// Hand the filename + record to NativeLoader.exportDocument(String, String) via JNI. That Java
// method launches the SAF create-document picker on the UI thread and writes to the chosen URI in
// onActivityResult -- so this call is fire-and-forget (no result flows back to native). Returns
// false only if the JNI plumbing itself fails.
static bool androidExportDocument(const std::string& suggestedName, const std::string& content) {
    JNIEnv* env = AttachCurrentThread();
    if (env == nullptr) return false;
    jobject activity = GetNativeLoaderInstance();
    if (activity == nullptr) { DetachCurrentThread(); return false; }

    jclass    cls = env->GetObjectClass(activity);
    jmethodID mid = env->GetMethodID(cls, "exportDocument",
                                     "(Ljava/lang/String;Ljava/lang/String;)V");
    bool ok = false;
    if (mid != nullptr) {
        jstring jName    = env->NewStringUTF(suggestedName.c_str());
        jstring jContent = env->NewStringUTF(content.c_str());
        env->CallVoidMethod(activity, mid, jName, jContent);
        env->DeleteLocalRef(jName);
        env->DeleteLocalRef(jContent);
        ok = true;
    }
    env->DeleteLocalRef(cls);
    DetachCurrentThread();
    return ok;
}
#endif

bool exportGameRecord(const char* historyPath, long lineIndex, long id, std::string& outMsg) {
    const std::string line = readRawLine(historyPath, lineIndex);
    if (line.empty()) {
        outMsg = "Export failed: record not found";
        return false;
    }

    const std::string fileName = "not_enough_balls_game_" + std::to_string(id) + ".json";

#if defined(PLATFORM_ANDROID)
    const bool ok = androidExportDocument(fileName, line);
    outMsg = ok ? "Choose a location..." : "Export failed";
    return ok;
#else
    std::error_code ec;
    std::filesystem::create_directories(EXPORT_DIR, ec); // no-op if present; never throws
    const std::string outPath = std::string(EXPORT_DIR) + "/" + fileName;

    std::ofstream ofs(outPath, std::ios::trunc | std::ios::binary);
    if (ofs) {
        ofs << line << '\n';
        ofs.flush();
    }
    if (!ofs || !ofs.good()) {
        outMsg = "Export failed: " + outPath;
        return false;
    }
    outMsg = "Saved: " + outPath;
    return true;
#endif
}
