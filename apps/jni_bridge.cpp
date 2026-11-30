// =============================================================================
//  jni_bridge.cpp - واجهة أندرويد (JNI) للعبة Age of Trade Winds
//  تستخدم نفس منطق apps/game.cpp عبر src/jeolotx_session.hpp
//  وتوفّر أيضاً بيانات الخريطة 2D للواجهة التفاعلية.
// =============================================================================
#include "jeolotx_session.hpp"
#include <jni.h>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

static Game* g_game = nullptr;
static std::string g_filesDir;
static int g_mapW = 720, g_mapH = 360;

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

// ----------------------------------------------------------------------------
//  تهيئة اللعبة
// ----------------------------------------------------------------------------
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
        << "اسحب الخريطة لتحريكها، قرّب بإصبعين، واضغط على إقليم لفحصه.\n";
    return toJava(env, out.str());
}

// ----------------------------------------------------------------------------
//  الأوامر النصية (تبقى متاحة بجانب الخريطة)
// ----------------------------------------------------------------------------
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
    return toJava(env, "JEOLOTX ENGINE — Age of Trade Winds\n"
                       "خريطة 2D تفاعلية + محرك C++ واحد عبر JNI، بلا Termux.\n");
}

// ----------------------------------------------------------------------------
//  الخريطة 2D: توليد PNG وإرجاع بايتاته إلى Java
// ----------------------------------------------------------------------------
static bool buildMapPng(std::vector<char>& out) {
    if (!g_game) return false;
    MapStyle st;
    st.targetWidth = 720;
    st.provinceBorders = true;
    st.stateBorders = true;
    st.rivers = true;
    st.capitals = true;
    PngImage img = renderMap(g_game->w, st);
    g_mapW = img.w;
    g_mapH = img.h;

    std::string path = g_filesDir.empty() ? "/data/local/tmp/jeolotx_map.png"
                                          : g_filesDir + "/_jeolotx_map.png";
    if (!img.write(path)) return false;
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !out.empty();
}

extern "C" JNIEXPORT jint JNICALL
Java_com_jeolotx_MainActivity_nativeMapWidth(JNIEnv*, jclass) {
    return g_mapW;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_jeolotx_MainActivity_nativeMapHeight(JNIEnv*, jclass) {
    return g_mapH;
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_com_jeolotx_MainActivity_nativeMapPng(JNIEnv* env, jclass) {
    std::vector<char> data;
    if (!buildMapPng(data) || data.empty()) return nullptr;
    jbyteArray arr = env->NewByteArray((jsize)data.size());
    if (!arr) return nullptr;
    env->SetByteArrayRegion(arr, 0, (jsize)data.size(),
                            reinterpret_cast<const jbyte*>(data.data()));
    return arr;
}

// إحداثيات بكسل الصورة -> معرّف الإقليم
extern "C" JNIEXPORT jint JNICALL
Java_com_jeolotx_MainActivity_nativeProvAt(JNIEnv*, jclass, jint px, jint py) {
    if (!g_game || g_mapW <= 0 || g_mapH <= 0) return -1;
    const World& w = g_game->w;
    int tx = clampi((int)((double)px * w.W / g_mapW), 0, w.W - 1);
    int ty = clampi((int)((double)py * w.H / g_mapH), 0, w.H - 1);
    int pid = w.provMap(tx, ty);
    if (pid < 0 || pid >= (int)w.provinces.size()) return -1;
    return pid;
}

// مركز الإقليم بإحداثيات بكسل الصورة (لرسم دائرة التحديد)
extern "C" JNIEXPORT jintArray JNICALL
Java_com_jeolotx_MainActivity_nativeProvCenter(JNIEnv* env, jclass, jint pid) {
    if (!g_game || pid < 0 || pid >= (int)g_game->w.provinces.size()) return nullptr;
    const World& w = g_game->w;
    Vec2 c = w.provinces[pid].center;
    jint out[2] = {
        clampi((int)(c.x * g_mapW / w.W), 0, g_mapW - 1),
        clampi((int)(c.y * g_mapH / w.H), 0, g_mapH - 1)
    };
    jintArray arr = env->NewIntArray(2);
    if (arr) env->SetIntArrayRegion(arr, 0, 2, out);
    return arr;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_jeolotx_MainActivity_nativeProvState(JNIEnv*, jclass, jint pid) {
    if (!g_game || pid < 0 || pid >= (int)g_game->w.provinces.size()) return -1;
    return g_game->w.provinces[pid].state;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_jeolotx_MainActivity_nativeProvinceInfo(JNIEnv* env, jclass, jint pid) {
    if (!g_game) return toJava(env, "✗ اللعبة غير مهيّأة بعد.\n");
    const World& w = g_game->w;
    if (pid < 0 || pid >= (int)w.provinces.size())
        return toJava(env, "هذا البحر ليس إقليماً.\n");

    const Province& p = w.provinces[pid];
    std::ostringstream out;
    out << "── الإقليم: " << p.name << "  (#" << pid << ") ──\n";
    out << "التضاريس: " << tdef(p.terrain).name << (p.coastal ? " • ساحلي" : "")
        << (p.river ? " • نهر" : "") << "\n";

    if (p.state >= 0 && p.state < (int)w.states.size()) {
        const State& s = w.states[p.state];
        out << "الولاية: " << s.name << "  (#" << s.id << ")\n";
        if (s.owner >= 0 && s.owner < (int)w.countries.size())
            out << "الدولة: " << w.countries[s.owner].name
                << " [" << w.countries[s.owner].tag << "]\n";
        else
            out << "الدولة: أرض أصلية غير مملوكة\n";
        out << "السكان: " << (long long)s.popTotal
            << "   الناتج: " << (long long)s.gdp << "\n";
        out << "البنية: " << (int)(s.infra * 100) << "%   الاضطراب: "
            << (int)(s.unrest * 100) << "%\n";
        if (s.native) out << "• ولاية أصلية (قابلة للاستعمار)\n";
        if (s.colony) out << "• مستعمرة\n";
        if (s.capitalProv == pid) out << "• عاصمة الولاية\n";
    }
    return toJava(env, out.str());
}
