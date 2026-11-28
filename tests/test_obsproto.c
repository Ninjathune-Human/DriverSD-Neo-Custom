/* Tests de la logique obs-websocket (sha256.h, b64.h, obsproto.h).
   Valeurs de reference calculees avec hashlib et base64 de Python. */
#include <stdio.h>
#include <stdlib.h>
#include "check.h"
#include "sha256.h"
#include "b64.h"
#include "obsproto.h"

static char hexbuf[65];
static const char *hex(const unsigned char h[32])
{
    int i;
    for (i = 0; i < 32; i++) snprintf(hexbuf + i * 2, 3, "%02x", h[i]);
    return hexbuf;
}

static char msg[2048];
static const char *ev(const char *type, const char *data)
{
    snprintf(msg, sizeof msg, "{\"op\":5,\"d\":{\"eventType\":\"%s\",\"eventIntent\":4,\"eventData\":%s}}", type, data);
    return msg;
}
static const char *resp(const char *id, const char *data)
{
    const char *colon = strchr(id, ':');
    char type[64];
    size_t n = colon ? (size_t)(colon - id) : strlen(id);
    memcpy(type, id, n);
    type[n] = 0;
    snprintf(msg, sizeof msg, "{\"op\":7,\"d\":{\"requestType\":\"%s\",\"requestId\":\"%s\","
             "\"requestStatus\":{\"result\":true,\"code\":100},\"responseData\":%s}}", type, id, data);
    return msg;
}
#define APPLY(s, m) obs_apply((s), (m), strlen(m))

static void test_hash_b64(void)
{
    unsigned char h[32], d[16];
    char o[16];
    size_t w = 0;
    sha256("abc", 3, h);
    CHECK_STR(hex(h), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    sha256("", 0, h);
    CHECK_STR(hex(h), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, h);
    CHECK_STR(hex(h), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(b64_encode((const unsigned char *)"foobar", 6, o, sizeof o) == 8);
    CHECK_STR(o, "Zm9vYmFy");
    CHECK(b64_encode((const unsigned char *)"fo", 2, o, sizeof o) == 4);
    CHECK_STR(o, "Zm8=");
    CHECK(b64_encode((const unsigned char *)"foobar", 6, o, 8) == 0);   /* pas de place pour NUL */
    CHECK(b64_decode("Zm9vYg==", d, sizeof d, &w) == 0 && w == 4 && memcmp(d, "foob", 4) == 0);
    CHECK(b64_decode("Zm9vYmFy", d, sizeof d, &w) == 0 && w == 6);
    CHECK(b64_decode("Zm9v!mFy", d, sizeof d, &w) == -1);
    CHECK(b64_decode("Zm9vYmFy", d, 5, &w) == -1);
}

static void test_auth(void)
{
    char a[45];
    char salt[128], ch[128];
    int na = -1;
    char *m;
    CHECK(obs_auth("supersecretpassword", "lM1GncleQOaCu9lT1yeUZhFYnqhsLLP1G5lAGo3ixaI=",
                   "+IxH4CnCiqpX1rM9scsNynZzbOe4KhDeYcTNS3PDaeY=", a) == 0);
    CHECK_STR(a, "1Ct943GAT+6YQUUX47Ia/ncufilbe6+oD6lY+5kaCu4=");
    {
        const char *h = "{\"op\":0,\"d\":{\"obsWebSocketVersion\":\"5.5.0\",\"rpcVersion\":1,"
                        "\"authentication\":{\"challenge\":\"CH\",\"salt\":\"SA\"}}}";
        CHECK(obs_parse_hello(h, strlen(h), &na, salt, ch) == 0 && na == 1);
        CHECK_STR(salt, "SA");
        CHECK_STR(ch, "CH");
    }
    {
        const char *h = "{\"op\":0,\"d\":{\"obsWebSocketVersion\":\"5.5.0\",\"rpcVersion\":1}}";
        CHECK(obs_parse_hello(h, strlen(h), &na, salt, ch) == 0 && na == 0);
    }
    CHECK(obs_parse_hello("{\"op\":2,\"d\":{}}", 15, &na, salt, ch) == -1);
    m = obs_identify_msg(NULL);
    CHECK(strstr(m, "authentication") == NULL && strstr(m, "\"eventSubscriptions\":76") != NULL);
    CHECK(strstr(m, "\"op\":1") != NULL && strstr(m, "\"rpcVersion\":1") != NULL);
    free(m);
    m = obs_identify_msg(a);
    CHECK(strstr(m, "\"authentication\":\"1Ct943GAT+6YQUUX47Ia/ncufilbe6+oD6lY+5kaCu4=\"") != NULL);
    free(m);
    m = obs_request_msg("ToggleRecord", "ToggleRecord", NULL);
    CHECK_STR(m, "{\"op\":6,\"d\":{\"requestType\":\"ToggleRecord\",\"requestId\":\"ToggleRecord\"}}");
    free(m);
    m = obs_request_msg("ToggleInputMute", "ToggleInputMute:Mic/Aux", "{\"inputName\":\"Mic/Aux\"}");
    CHECK_STR(m, "{\"op\":6,\"d\":{\"requestType\":\"ToggleInputMute\",\"requestId\":\"ToggleInputMute:Mic/Aux\","
                 "\"requestData\":{\"inputName\":\"Mic/Aux\"}}}");
    free(m);
}

static void test_state(void)
{
    obs_state s;
    obs_state_reset(&s);
    CHECK(APPLY(&s, ev("RecordStateChanged", "{\"outputActive\":true,\"outputState\":\"OBS_WEBSOCKET_OUTPUT_STARTED\"}")) == OBS_CH_RECORD);
    CHECK(s.recording == 1 && obs_is_lit(&s, OBS_RECORD, NULL));
    CHECK(APPLY(&s, ev("StreamStateChanged", "{\"outputActive\":true,\"outputState\":\"OBS_WEBSOCKET_OUTPUT_STARTED\"}")) == OBS_CH_STREAM);
    CHECK(obs_is_lit(&s, OBS_STREAM, NULL));
    CHECK(APPLY(&s, ev("CurrentProgramSceneChanged", "{\"sceneName\":\"Cr\xC3\xA9" "a\",\"sceneUuid\":\"u\"}")) == OBS_CH_SCENE);
    CHECK(obs_is_lit(&s, OBS_SCENE, "Cr\xC3\xA9" "a") && !obs_is_lit(&s, OBS_SCENE, "Jeu"));
    CHECK(APPLY(&s, ev("InputMuteStateChanged", "{\"inputName\":\"Micro\",\"inputUuid\":\"u\",\"inputMuted\":true}")) == OBS_CH_MUTE);
    CHECK(obs_is_lit(&s, OBS_MUTE, "Micro"));
    CHECK(APPLY(&s, resp("GetInputMute:Mic/Aux", "{\"inputMuted\":true}")) == OBS_CH_MUTE && obs_is_lit(&s, OBS_MUTE, "Mic/Aux"));
    CHECK(APPLY(&s, resp("GetInputMute:Mic/Aux", "{\"inputMuted\":false}")) == OBS_CH_MUTE && !obs_is_lit(&s, OBS_MUTE, "Mic/Aux"));
    CHECK(APPLY(&s, resp("ToggleInputMute:Micro", "{\"inputMuted\":false}")) == OBS_CH_MUTE && !obs_is_lit(&s, OBS_MUTE, "Micro"));
    CHECK(APPLY(&s, resp("GetSceneList", "{\"currentProgramSceneName\":\"Jeu\",\"scenes\":[]}")) == OBS_CH_SCENE);
    CHECK(obs_is_lit(&s, OBS_SCENE, "Jeu"));
    CHECK(APPLY(&s, resp("GetRecordStatus", "{\"outputActive\":false}")) == OBS_CH_RECORD && !s.recording);
    CHECK(APPLY(&s, resp("ToggleStream", "{\"outputActive\":false}")) == OBS_CH_STREAM && !s.streaming);
    CHECK(APPLY(&s, resp("GetRecordStatus", "{\"outputActive\":false}")) == 0);      /* rien ne change */
    CHECK(APPLY(&s, ev("SceneListChanged", "{\"scenes\":[]}")) == 0);
    CHECK(APPLY(&s, "{\"op\":2,\"d\":{\"negotiatedRpcVersion\":1}}") == 0);
    CHECK(APPLY(&s, "{pas du json") == -1);
    obs_state_reset(&s);
    CHECK(!obs_is_lit(&s, OBS_RECORD, NULL) && !obs_is_lit(&s, OBS_MUTE, "Micro") && !obs_is_lit(&s, OBS_SCENE, "Jeu"));
}

int main(void)
{
    test_hash_b64();
    test_auth();
    test_state();
    FIN("test_obsproto");
}
