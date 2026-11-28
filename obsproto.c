/* obsproto.c - logique obs-websocket 5 (docs/generated/protocol.md d'obs-websocket). */
#include <stdlib.h>
#include <string.h>
#include "obsproto.h"
#include "json.h"
#include "sha256.h"
#include "b64.h"

/* base64(sha256(base64(sha256(password + salt)) + challenge)) */
int obs_auth(const char *password, const char *salt, const char *challenge, char out[45])
{
    size_t lp = strlen(password), ls = strlen(salt), lc = strlen(challenge);
    unsigned char h[32];
    char secret[45];
    char *buf = (char *)malloc((lp + ls > 44 + lc ? lp + ls : 44 + lc) + 1);
    if (!buf) return -1;
    memcpy(buf, password, lp);
    memcpy(buf + lp, salt, ls);
    sha256(buf, lp + ls, h);
    if (b64_encode(h, 32, secret, sizeof secret) != 44) { free(buf); return -1; }
    memcpy(buf, secret, 44);
    memcpy(buf + 44, challenge, lc);
    sha256(buf, 44 + lc, h);
    free(buf);
    return b64_encode(h, 32, out, 45) == 44 ? 0 : -1;
}

int obs_parse_hello(const char *json, size_t len, int *needs_auth, char salt[128], char challenge[128])
{
    jval *v = json_parse(json, len);
    const jval *d = json_get(v, "d"), *a;
    int rc = -1;
    if (json_num(json_get(v, "op"), -1) == 0 && json_type(d) == J_OBJ) {
        a = json_get(d, "authentication");
        *needs_auth = json_type(a) == J_OBJ;
        salt[0] = challenge[0] = 0;
        if (*needs_auth) {
            utf8_copy(salt, 128, json_str(json_get(a, "salt"), ""));
            utf8_copy(challenge, 128, json_str(json_get(a, "challenge"), ""));
        }
        rc = 0;
    }
    json_free(v);
    return rc;
}

char *obs_identify_msg(const char *auth)
{
    jbuf b;
    char *s;
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "op"); jb_int(&b, 1);
    jb_key(&b, "d");
    jb_obj_begin(&b);
    jb_key(&b, "rpcVersion"); jb_int(&b, 1);
    if (auth) { jb_key(&b, "authentication"); jb_str(&b, auth); }
    jb_key(&b, "eventSubscriptions"); jb_int(&b, OBS_SUBSCRIPTIONS);
    jb_obj_end(&b);
    jb_obj_end(&b);
    s = jb_take(&b);
    jb_free(&b);
    return s;
}

char *obs_request_msg(const char *type, const char *id, const char *data_json)
{
    jbuf b;
    char *s;
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "op"); jb_int(&b, 6);
    jb_key(&b, "d");
    jb_obj_begin(&b);
    jb_key(&b, "requestType"); jb_str(&b, type);
    jb_key(&b, "requestId"); jb_str(&b, id);
    if (data_json) { jb_key(&b, "requestData"); jb_raw(&b, data_json); }
    jb_obj_end(&b);
    jb_obj_end(&b);
    s = jb_take(&b);
    jb_free(&b);
    return s;
}

void obs_state_reset(obs_state *s) { memset(s, 0, sizeof *s); }

static int set_flag(int *field, int value, int ch)
{
    value = value ? 1 : 0;
    if (*field == value) return 0;
    *field = value;
    return ch;
}

static int set_scene(obs_state *s, const char *name)
{
    if (!name || strcmp(s->scene, name) == 0) return 0;
    utf8_copy(s->scene, sizeof s->scene, name);
    return OBS_CH_SCENE;
}

static int set_mute(obs_state *s, const char *name, int muted)
{
    int i;
    if (!name || !*name) return 0;
    muted = muted ? 1 : 0;
    for (i = 0; i < s->mute_count; i++)
        if (strcmp(s->mutes[i].name, name) == 0) {
            if (s->mutes[i].muted == muted) return 0;
            s->mutes[i].muted = muted;
            return OBS_CH_MUTE;
        }
    if (s->mute_count >= (int)(sizeof s->mutes / sizeof s->mutes[0])) return 0;
    utf8_copy(s->mutes[s->mute_count].name, sizeof s->mutes[0].name, name);
    s->mutes[s->mute_count].muted = muted;
    s->mute_count++;
    return OBS_CH_MUTE;
}

int obs_apply(obs_state *s, const char *json, size_t len)
{
    jval *v = json_parse(json, len);
    const jval *d = json_get(v, "d");
    int op, ch = 0;
    if (!v) return -1;
    op = (int)json_num(json_get(v, "op"), -1);
    if (op == 5) {
        const char *type = json_str(json_get(d, "eventType"), "");
        const jval *e = json_get(d, "eventData");
        if (strcmp(type, "RecordStateChanged") == 0)
            ch = set_flag(&s->recording, json_bool(json_get(e, "outputActive"), 0), OBS_CH_RECORD);
        else if (strcmp(type, "StreamStateChanged") == 0)
            ch = set_flag(&s->streaming, json_bool(json_get(e, "outputActive"), 0), OBS_CH_STREAM);
        else if (strcmp(type, "CurrentProgramSceneChanged") == 0)
            ch = set_scene(s, json_str(json_get(e, "sceneName"), NULL));
        else if (strcmp(type, "InputMuteStateChanged") == 0)
            ch = set_mute(s, json_str(json_get(e, "inputName"), NULL), json_bool(json_get(e, "inputMuted"), 0));
    } else if (op == 7 && json_bool(json_get(json_get(d, "requestStatus"), "result"), 0)) {
        const char *id = json_str(json_get(d, "requestId"), "");
        const jval *r = json_get(d, "responseData");
        const char *colon = strchr(id, ':');
        size_t tl = colon ? (size_t)(colon - id) : strlen(id);
#define IS(t) (tl == strlen(t) && strncmp(id, t, tl) == 0)
        if (IS("GetSceneList"))
            ch = set_scene(s, json_str(json_get(r, "currentProgramSceneName"), NULL));
        else if (IS("GetRecordStatus") || IS("ToggleRecord"))
            ch = set_flag(&s->recording, json_bool(json_get(r, "outputActive"), 0), OBS_CH_RECORD);
        else if (IS("GetStreamStatus") || IS("ToggleStream"))
            ch = set_flag(&s->streaming, json_bool(json_get(r, "outputActive"), 0), OBS_CH_STREAM);
        else if ((IS("GetInputMute") || IS("ToggleInputMute")) && colon)
            ch = set_mute(s, colon + 1, json_bool(json_get(r, "inputMuted"), 0));
#undef IS
    }
    json_free(v);
    return ch;
}

int obs_is_lit(const obs_state *s, obs_op op, const char *name)
{
    int i;
    switch (op) {
    case OBS_RECORD: return s->recording;
    case OBS_STREAM: return s->streaming;
    case OBS_SCENE: return name && s->scene[0] && strcmp(s->scene, name) == 0;
    case OBS_MUTE:
        for (i = 0; name && i < s->mute_count; i++)
            if (strcmp(s->mutes[i].name, name) == 0) return s->mutes[i].muted;
        return 0;
    }
    return 0;
}
