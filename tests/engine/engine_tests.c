#include <stdio.h>
#include <string.h>

#include "jx3dps.h"
#define CHECK(x)                                              \
    do {                                                      \
        if (!(x)) {                                           \
            fprintf(stderr, "failed at line %d\n", __LINE__); \
            return 1;                                         \
        }                                                     \
    } while (0)

int main(void)
{
    jx3dps_engine *a = jx3dps_create();
    jx3dps_engine *b = jx3dps_create();
    CHECK(a && b && jx3dps_abi_version() == 1);
    const char *schools = jx3dps_call(a, "{\"op\":\"schools\"}");
    CHECK(strstr(schools, "\"items\"") && strstr(schools, "/use 风·灭虚") && strstr(schools, "/use 志介"));
    CHECK(!strstr(schools, "使用风腰坠") && !strstr(schools, "使用橙武"));
    const char *preset = "{\"op\":\"start\",\"scenario\":\"mw\",\"seconds\":10,\"iterations\":1,\"seed\":\"42\"}";
    CHECK(strstr(jx3dps_call(a, preset), "\"completed\":0"));
    char reference[8192];
    snprintf(reference, sizeof(reference), "%s", jx3dps_call(a, "{\"op\":\"next\"}"));
    CHECK(strstr(reference, "\"checksum\""));
    CHECK(strstr(jx3dps_call(a, "{\"op\":\"start\",\"scenario\":\"mw\",\"seconds\":10,\"iterations\":1,\"seed\":\"42\","
                                "\"config\":{\"attributes\":{\"crit\":2741}}}"), "\"completed\":0"));
    CHECK(strcmp(reference, jx3dps_call(a, "{\"op\":\"next\"}")) == 0);
    const char *start = "{\"op\":\"start\",\"scenario\":\"tx\",\"seconds\":300,\"iterations\":129,\"seed\":\"42\","
                        "\"macro\":\"/cast sanchai\",\"attributes\":{}}";
    CHECK(strstr(jx3dps_call(a, start), "\"completed\":0"));
    CHECK(strstr(jx3dps_call(b, "{"), "\"error\""));
    CHECK(strstr(jx3dps_call(a, "{\"op\":\"next\"}"), "\"completed\":128"));
    CHECK(jx3dps_completed(a) == 128 && jx3dps_completed(b) == 0);
    CHECK(strstr(jx3dps_call(a, "{\"op\":\"next\"}"), "\"checksum\""));
    CHECK(strstr(jx3dps_call(a, "{\"op\":\"next\"}"), "\"error\""));
    const char *debug_start = "{\"op\":\"start\",\"scenario\":\"mw\",\"seconds\":5,\"iterations\":1,\"seed\":\"42\","
                              "\"macro\":\"/cast gong\",\"debug\":true,\"breakpoints\":[]}";
    CHECK(strstr(jx3dps_call(b, start), "\"completed\":0"));
    CHECK(strstr(jx3dps_call(b, debug_start), "\"finished\":false"));
    CHECK(strstr(jx3dps_call(b, "{\"op\":\"debug\",\"action\":\"continue\"}"), "\"finished\":true"));
    const char *phases = "{\"op\":\"start\",\"scenario\":\"tx\",\"seconds\":5,\"iterations\":1,\"seed\":\"42\","
                         "\"macro\":\"macro 起手\\n/switch 常规循环\\nmacro 常规循环\\n/cast 三环套月\","
                         "\"debug\":true,\"breakpoints\":[4]}";
    CHECK(strstr(jx3dps_call(b, phases), "\"currentMacro\":\"起手\""));
    const char *switched = jx3dps_call(b, "{\"op\":\"debug\",\"action\":\"continue\"}");
    CHECK(strstr(switched, "\"currentMacro\":\"常规循环\"") && strstr(switched, "\"line\":4") &&
          strstr(switched, "\"breakpoint\":true") && strstr(switched, "\"frame\":0"));
    const char *targets = "{\"op\":\"start\",\"scenario\":\"hjy\",\"seconds\":5,\"iterations\":1,\"seed\":\"42\","
                          "\"debug\":true,\"breakpoints\":[],\"macro\":\"/cast [target_id=2] 商阳指\","
                          "\"config\":{\"encounter\":{\"targets\":["
                          "{\"name\":\"A\",\"max_life\":1000,\"enter\":0,\"leave\":100,\"initial\":{},\"events\":[]},"
                          "{\"name\":\"B\",\"max_life\":1000,\"enter\":8,\"leave\":100,\"initial\":{},\"events\":[]}],"
                          "\"switches\":[{\"frame\":0,\"index\":0},{\"frame\":8,\"index\":1}],\"windows\":[]}}}";
    CHECK(strstr(jx3dps_call(b, targets), "\"targetId\":1"));
    CHECK(strstr(jx3dps_call(b, "{\"op\":\"debug\",\"action\":\"continue\"}"), "\"targetId\":2"));
    const char *trace = jx3dps_call(b, "{\"op\":\"debug\",\"action\":\"trace\"}");
    CHECK(strstr(trace, "\"targetId\":1") && strstr(trace, "\"targetId\":2") && strstr(trace, "\"target\":2"));
    CHECK(strstr(jx3dps_call(b, start), "\"completed\":0"));
    CHECK(strstr(jx3dps_call(b, "{\"op\":\"next\"}"), "\"completed\":128"));
    jx3dps_destroy(a);
    jx3dps_destroy(b);
    return 0;
}
