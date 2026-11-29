// =============================================================================
//  jni_bridge.cpp - واجهة أندرويد (JNI) للعبة Age of Trade Winds
//  تستخدم نفس منطق apps/game.cpp عبر src/jeolotx_session.hpp
// =============================================================================
#include "jeolotx_session.hpp"
#include <jni.h>
#include <sstream>

static Game* g_game = nullptr;
static std::string g_filesDir;

static std::string fromJava(JNIEnv* env, jstring s) {
    if (!s) return std::string();
    const char* p = env->GetStringUTFChars(s, nullptr);
    std::string out(p ? p : "");
    if (p) env->ReleaseStringUTFChars(s, p);
    return out;
}

// يجعل مسارات الحفظ/الخريطة داخل مجلد بيانات التطبيق على أندرويد
static std::string localize(std::string cmd) {
    const char* keys[] = {"save", "load", "map"};
    for (const char* k : keys) {
        std::string key(k);
        std::string prefix = key + " ";
        if (cmd.rfind(prefix, 0) != 0) continue;
        size_t start = prefix.size();
        size_t end = cmd.find(' ', start);
        std::string name = cmd.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (name.empty() || name[0] == '/') return cmd;
        std::string rest = (end == std::string::npos) ? std::string() : cmd.substr(end);
        return prefix + g_filesDir + "/" + name + rest;
    }
    return cmd;
}

static jstring toJava(JNIEnv* env, const std::string& s) {
    return env->NewStringUTF(s.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_jeolotx_MainActivity_nativeInit(JNIEnv* env, jclass, jstring jdir) {
    g_filesDir = fromJava(env, jdir);
    delete g_game;
    g_game = new Game();

    GenSettings set;
    set.seed = 1836;
    set.width = 256;
    set.height = 128;
    set.landProvinces = 180;
    set.seaProvinces = 60;
    set.countries = 8;
    g_game->w.set = set;

    initWorld(g_game->w);
    g_game->player = 0;

    std::ostringstream out;
    out << "╔══════════════════════════════════════════════╗\n"
        << "║  Age of Trade Winds — عصر الرياح التجارية   ║\n"
        << "╚══════════════════════════════════════════════╝\n"
        << "✓ العالم جاهز. أنت " << pc(*g_game).name << " [" << pc(*g_game).tag << "].\n"
        << "اضغط الأزرار أو اكتب أمراً مثل: help / status / next 12\n";
    return toJava(env, out.str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_jeolotx_MainActivity_nativeCommand(JNIEnv* env, jclass, jstring jcmd) {
    if (!g_game) return toJava(env, "✗ اللعبة غير مهيّأة بعد.\n");
    std::string cmd = localize(fromJava(env, jcmd));
    if (cmd.empty()) return toJava(env, "");

    std::ostringstream captured;
    std::streambuf* old = std::cout.rdbuf(captured.rdbuf());
    Result r = ERROR;
    try {
        r = runCommand(*g_game, cmd, true);
    } catch (const std::exception& e) {
        captured << "✗ خطأ داخلي: " << e.what() << "\n";
    } catch (...) {
        captured << "✗ خطأ داخلي غير معروف\n";
    }
    std::cout.rdbuf(old);

    std::string out = captured.str();
    if (out.empty()) out = "✓ تم التنفيذ.\n";
    if (r == ERROR && out.find("✗") == std::string::npos)
        out += "✗ تعذّر تنفيذ الأمر.\n";
    return toJava(env, out);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_jeolotx_MainActivity_nativeAbout(JNIEnv* env, jclass) {
    return toJava(env, "JEOLOTX ENGINE — Age of Trade Winds\nمبنية على نفس محرك C++ (JNI).\n");
}
