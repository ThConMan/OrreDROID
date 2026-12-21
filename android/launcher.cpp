#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string>
#include <vector>

namespace node { int Start(int argc, char** argv); }

extern "C" JNIEXPORT jint JNICALL Java_app_orredroid_WebLauncherActivity_runLauncher(
    JNIEnv* env, jclass, jstring entry, jint fd, jobjectArray keys, jobjectArray values)
{
    for (jsize i = 0; i < env->GetArrayLength(keys); ++i) {
        auto key = (jstring)env->GetObjectArrayElement(keys, i);
        auto value = (jstring)env->GetObjectArrayElement(values, i);
        const char* name = env->GetStringUTFChars(key, nullptr);
        const char* text = env->GetStringUTFChars(value, nullptr);
        setenv(name, text, 1);
        env->ReleaseStringUTFChars(value, text);
        env->ReleaseStringUTFChars(key, name);
        env->DeleteLocalRef(value);
        env->DeleteLocalRef(key);
    }
    const std::string socket = std::to_string(fd);
    setenv("ORRE_FD", socket.c_str(), 1);
    const std::string log = std::string(getenv("ORRE_DATA")) + "/launcher.log";
    if (freopen(log.c_str(), "w", stderr)) {
        setvbuf(stderr, nullptr, _IONBF, 0);
        dup2(fileno(stderr), STDOUT_FILENO);
        setvbuf(stdout, nullptr, _IONBF, 0);
    }
    const char* path = env->GetStringUTFChars(entry, nullptr);
    std::string script(path);
    env->ReleaseStringUTFChars(entry, path);
    // Node expects one contiguous, writable argv buffer.
    std::vector<char> words;
    const size_t capacity = sizeof("node") + sizeof("--jitless") + script.size() + 1;
    words.reserve(capacity);
    char* argv[4] = {};
    const char* args[] = {"node", "--jitless", script.c_str()};
    for (unsigned i = 0; i < 3; ++i) {
        const char* value = args[i];
        const size_t offset = words.size();
        do { words.push_back(*value); } while (*value++);
        argv[i] = words.data() + offset;
    }
    return node::Start(3, argv);
}
