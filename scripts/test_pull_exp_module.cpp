// 拉野经验模块单元测试。单独编译，不链 hook.dll。
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../War3Launcher/hooker/war3hook_ai_pull_exp.inl"

static int g_fails = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++g_fails; \
    } \
} while (0)

static const wchar_t *kFile = L"D:\\Qt\\workspace\\War3Analysis\\artifacts\\pull-exp-module\\pull_exp_agg.tsv";

static bool nearf(float a, float b)
{
    return fabsf(a - b) <= 1e-4f;
}

static AiPullExpObs makeObs(const char *camp, int who, const char *outcome, float hit, const char *dir,
    float exitX, float exitY, int waves, unsigned creep, unsigned skill, int heroDie, const char *path)
{
    AiPullExpObs obs;
    memset(&obs, 0, sizeof(obs));
    obs.mapVer = "dota683d";
    obs.ruleVer = "pull-exp-1";
    obs.hero = "Opgh";
    obs.camp = camp;
    obs.who = who;
    obs.outcome = outcome;
    obs.hitSec = hit;
    obs.dir = dir;
    obs.startX = 1.f;
    obs.startY = 2.f;
    obs.exitX = exitX;
    obs.exitY = exitY;
    obs.waves = waves;
    obs.creepMask = (uint16_t)creep;
    obs.skillMask = (uint8_t)skill;
    obs.heroDie = heroDie;
    obs.courierDie = 0;
    obs.path = path;
    return obs;
}

static bool recordN(const AiPullExpObs &obs, int count)
{
    for (int i = 0; i < count; ++i) {
        if (!aiPullExpRecord(obs, kFile)) return false;
    }
    return true;
}

static std::string readFile()
{
    FILE *file = nullptr;
#if defined(_MSC_VER)
    if (_wfopen_s(&file, kFile, L"rb") != 0) file = nullptr;
#else
    file = _wfopen(kFile, L"rb");
#endif
    std::string text;
    if (!file) return text;
    char buf[256];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof(buf), file)) > 0) text.append(buf, n);
    fclose(file);
    return text;
}

static bool fieldOf(const std::string &text, const char *camp, const char *dir, const char *skill, int index, std::string *out)
{
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> cols = aiPullExpSplitTab(line);
        if (cols.size() < 24) continue;
        if (cols[3] == camp && cols[5] == dir && cols[7] == skill) {
            *out = cols[(size_t)index];
            return true;
        }
    }
    return false;
}

static void testMissingFile()
{
    aiPullExpReset();
    DeleteFileW(kFile);
    CHECK(aiPullExpLoad(kFile));
    AiPullExpAdvice advice;
    CHECK(!aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "SW", 0x8, 0, &advice));
}

static void testEma()
{
    aiPullExpReset();
    AiPullExpObs ok = makeObs("I5", 0, "ok", 51.f, "SW", 100.f, 200.f, 1, 0x8, 0, 0, "p51");
    AiPullExpObs fail = makeObs("I5", 0, "fail", 59.f, "SW", 9.f, 9.f, 1, 0x8, 0, 0, "bad");
    AiPullExpObs oldDead = makeObs("I5", 0, "old_dead", 59.f, "SW", 9.f, 9.f, 1, 0x8, 0, 0, "old");
    CHECK(aiPullExpRecord(ok, kFile));
    CHECK(aiPullExpRecord(fail, kFile));
    CHECK(aiPullExpRecord(oldDead, kFile));

    const float emaOk = aiPullExpBlend(1.f, 0.f);
    const float emaFail = aiPullExpBlend(0.f, 1.f);
    const float risk = 0.65f * emaFail;
    const float utility = emaOk - 0.50f * risk;

    std::string text = readFile();
    std::string cell;
    CHECK(fieldOf(text, "I5", "SW", "0x0", 8, &cell) && cell == "3");
    CHECK(fieldOf(text, "I5", "SW", "0x0", 9, &cell) && cell == "1");
    CHECK(fieldOf(text, "I5", "SW", "0x0", 10, &cell) && cell == "1");
    CHECK(fieldOf(text, "I5", "SW", "0x0", 11, &cell) && cell == "1");
    CHECK(fieldOf(text, "I5", "SW", "0x0", 14, &cell));
    float got = 0.f;
    CHECK(aiPullExpParseFloat(cell.c_str(), &got) && nearf(got, emaOk));
    CHECK(fieldOf(text, "I5", "SW", "0x0", 15, &cell));
    CHECK(aiPullExpParseFloat(cell.c_str(), &got) && nearf(got, emaFail));
    CHECK(fieldOf(text, "I5", "SW", "0x0", 18, &cell));
    CHECK(aiPullExpParseFloat(cell.c_str(), &got) && nearf(got, 51.f));
    CHECK(fieldOf(text, "I5", "SW", "0x0", 21, &cell));
    CHECK(aiPullExpParseFloat(cell.c_str(), &got) && nearf(got, risk));
    CHECK(fieldOf(text, "I5", "SW", "0x0", 23, &cell) && cell == "p51");

    AiPullExpAdvice advice;
    CHECK(aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "SW", 0x8, 0, &advice));
    CHECK(advice.n == 3);
    CHECK(nearf(advice.hitSec, 51.f));
    CHECK(nearf(advice.exitX, 100.f) && nearf(advice.exitY, 200.f));
    CHECK(nearf(advice.risk, risk));
    CHECK(nearf(advice.utility, utility));
    CHECK(strcmp(advice.path, "p51") == 0);

    // 只有 old_dead 时失败 EMA 保持 0；接下来第一次 fail 直接记成 1，而不是 0.15。
    aiPullExpReset();
    AiPullExpObs onlyOld = makeObs("B5", 0, "old_dead", 50.f, "SW", 1.f, 1.f, 1, 0x1, 0, 0, "-");
    AiPullExpObs firstFail = makeObs("B5", 0, "fail", 50.f, "SW", 1.f, 1.f, 1, 0x1, 0, 0, "-");
    CHECK(recordN(onlyOld, 2));
    CHECK(aiPullExpRecord(firstFail, kFile));
    text = readFile();
    CHECK(fieldOf(text, "B5", "SW", "0x0", 15, &cell));
    CHECK(aiPullExpParseFloat(cell.c_str(), &got) && nearf(got, 1.f));
    CHECK(fieldOf(text, "B5", "SW", "0x0", 11, &cell) && cell == "2");
    CHECK(fieldOf(text, "B5", "SW", "0x0", 18, &cell) && cell == "-");

    // waves >= 2 补 bit4。
    aiPullExpReset();
    AiPullExpObs wave = makeObs("I5", 0, "ok", 52.f, "SW", 7.f, 8.f, 2, 0x8, 0, 0, "wave");
    CHECK(recordN(wave, 3));
    text = readFile();
    CHECK(fieldOf(text, "I5", "SW", "0x0", 6, &cell) && cell == "0x18");
}

static void testHeroDieFiltered()
{
    aiPullExpReset();
    AiPullExpObs dead = makeObs("I5", 0, "fail", 53.f, "SW", 1.f, 1.f, 1, 0x4, 0, 1, "dead");
    CHECK(recordN(dead, 3));
    std::string text = readFile();
    std::string cell;
    float got = 0.f;
    CHECK(fieldOf(text, "I5", "SW", "0x0", 16, &cell));
    CHECK(aiPullExpParseFloat(cell.c_str(), &got) && nearf(got, 1.f));
    CHECK(fieldOf(text, "I5", "SW", "0x0", 21, &cell));
    CHECK(aiPullExpParseFloat(cell.c_str(), &got) && got >= 0.55f);
    AiPullExpAdvice advice;
    CHECK(!aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "SW", 0x4, 0, &advice));
}

static void testFallback()
{
    aiPullExpReset();
    AiPullExpObs exact = makeObs("I5", 0, "ok", 52.f, "SW", 10.f, 20.f, 1, 0x8, 0x1, 0, "A");
    AiPullExpObs otherSkill = makeObs("I5", 0, "ok", 40.f, "SW", 30.f, 40.f, 1, 0x8, 0x2, 0, "B");
    AiPullExpObs otherSkillFail = makeObs("I5", 0, "fail", 40.f, "SW", 1.f, 1.f, 1, 0x8, 0x2, 0, "B");
    AiPullExpObs otherDir = makeObs("I5", 0, "ok", 41.f, "NE", 50.f, 60.f, 1, 0x8, 0, 0, "C");
    AiPullExpObs otherDirFail = makeObs("I5", 0, "fail", 41.f, "NE", 1.f, 1.f, 1, 0x8, 0, 0, "C");
    CHECK(recordN(exact, 3));
    CHECK(recordN(otherSkill, 3));
    CHECK(aiPullExpRecord(otherSkillFail, kFile));
    CHECK(recordN(otherDir, 3));
    CHECK(aiPullExpRecord(otherDirFail, kFile));

    AiPullExpAdvice advice;
    CHECK(aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "SW", 0x8, 0x1, &advice));
    CHECK(strcmp(advice.path, "A") == 0);
    CHECK(nearf(advice.hitSec, 52.f));

    CHECK(aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "SW", 0x8, 0x9, &advice));
    CHECK(strcmp(advice.path, "A") == 0);

    CHECK(aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "NE", 0x8, 0, &advice));
    CHECK(strcmp(advice.path, "C") == 0);

    CHECK(aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "NE", 0x8, 0x7, &advice));
    CHECK(strcmp(advice.path, "C") == 0);

    CHECK(aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "E", 0x8, 0x7, &advice));
    CHECK(strcmp(advice.path, "A") == 0);

    CHECK(!aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "I5", 0, "SW", 0x1, 0x1, &advice));
}

static void testReload()
{
    aiPullExpReset();
    AiPullExpObs ok = makeObs("E5", 1, "ok", 51.5f, "W", 784.f, -4432.f, 1, 0x8, 0x1, 0, "3056:-3940@53.3>2440:-4250@59.0");
    CHECK(recordN(ok, 3));
    AiPullExpAdvice before;
    CHECK(aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "E5", 1, "W", 0x8, 0x1, &before));
    aiPullExpReset();
    AiPullExpAdvice cleared;
    CHECK(!aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "E5", 1, "W", 0x8, 0x1, &cleared));
    CHECK(aiPullExpLoad(kFile));
    AiPullExpAdvice after;
    CHECK(aiPullExpQuery("dota683d", "pull-exp-1", "Opgh", "E5", 1, "W", 0x8, 0x1, &after));
    CHECK(after.n == 3);
    CHECK(nearf(after.hitSec, before.hitSec));
    CHECK(nearf(after.exitX, 784.f));
    CHECK(nearf(after.exitY, -4432.f));
    CHECK(nearf(after.utility, before.utility));
    CHECK(nearf(after.risk, before.risk));
    CHECK(strcmp(after.path, "3056:-3940@53.3>2440:-4250@59.0") == 0);
    CHECK(GetFileAttributesW((std::wstring(kFile) + L".tmp").c_str()) == INVALID_FILE_ATTRIBUTES);

    std::string text = readFile();
    CHECK(text.find("# ai_pull_exp v1") == 0 || text.find("# ai_pull_exp v1") != std::string::npos);
    std::string cell;
    CHECK(fieldOf(text, "E5", "W", "0x1", 4, &cell) && cell == "courier");
}

int main()
{
    CreateDirectoryW(L"D:\\Qt\\workspace\\War3Analysis\\artifacts", nullptr);
    CreateDirectoryW(L"D:\\Qt\\workspace\\War3Analysis\\artifacts\\pull-exp-module", nullptr);

    testMissingFile();
    testEma();
    testHeroDieFiltered();
    testFallback();
    testReload();

    if (g_fails) {
        fprintf(stderr, "%d checks failed\n", g_fails);
        return 1;
    }
    printf("PASS\n");
    return 0;
}
