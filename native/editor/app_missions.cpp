/* The editor's mission pages (mission_pages.h) and its mission timers: the pages the game's own mission tables give, their
 * titles from the index beside the editor, and the extraction countdown kept to the saved values while it runs. */
#include <optional>
#include "app_internal.h"
#include "mission_pages.h"
#include "mission_time_limit.h"
#include "mission_timer_receipt.h"

namespace editorapp
{
static missionpages::Titles IndexedMissionTitles(const std::vector<missionpages::Scope>& scopes,
    const missionpages::ObjectiveTitleKeys& objectiveKeys, missionpages::Titles& objectiveTitles)
{
    std::wstring path = hfjson::Wide(g_host.modFolder) + L"\\mission-title-index.bin";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER length;
    missionpages::Titles titles;
    if (GetFileSizeEx(file, &length) && length.QuadPart >= 0 && length.QuadPart < 32ll * 1024ll * 1024ll)
        titles = missionpages::ReadTitleIndex((size_t)length.QuadPart, scopes, [file](size_t offset, void* data, size_t bytes) {
            LARGE_INTEGER at;
            at.QuadPart = offset;
            DWORD got = 0;
            return SetFilePointerEx(file, at, NULL, FILE_BEGIN) && ReadFile(file, data, (DWORD)bytes, &got, NULL) && got == bytes;
        }, objectiveKeys, &objectiveTitles);
    CloseHandle(file);
    return titles;
}

static std::string MissionRoleSession()
{
    char text[33];
    if (GetEnvironmentVariableA("HELLFORGE_MISSION_ROLE_SESSION", text, sizeof text) != 32) return {};
    return std::string(text, 32);
}

// Same-directory atomic publish. Role candidates are local to this run; do not send them to a lobby.
static void PublishMissionRoles(const missionpages::RoleSnapshot& roles, const std::string& session)
{
    const auto payload = missionpages::EncodeRoleSnapshot(roles, session);
    if (payload.empty()) return;
    const auto folder = MissionReceiptDirectory();
    if (folder.empty()) return;
    const auto destination = folder + L"\\mission-objective-roles.v1";
    const auto temporary = destination + L".tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    const bool ok = WriteFile(file, payload.data(), (DWORD)payload.size(), &written, nullptr) && written == payload.size();
    CloseHandle(file);
    if (!ok || !MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING))
        DeleteFileW(temporary.c_str());
}

static bool g_mainCountdownShown;
static bool MainCountdownAvailable()
{
    HMODULE loader;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(g_host.api->build_id), &loader)) return false;
    auto supported = reinterpret_cast<int (*)()>(GetProcAddress(loader, "hf_mission_countdown_supported"));
    return supported && supported();
}

void AddMissionPages()
{
    if (!g_catalogOk || g_layout != 25480438 || !g_host.api->module_base || !g_host.api->read) return;
    size_t size = 0;
    uintptr_t game = g_host.api->module_base("game.dll", &size);
    missionpages::RoleSnapshot roles;
    const auto session = MissionRoleSession();
    const auto read = [](uintptr_t at, void* out, size_t bytes) { return g_host.api->read(at, out, bytes) == 0; };
    auto scopes = missionpages::Read(game, size, read, &roles);
    if (!scopes.empty())
    {
        StartMissionTimers();
        InstallOperationStatus(game, size);
    }
    if (!session.empty()) PublishMissionRoles(roles, session);
    missionpages::Titles titles;
    missionpages::Titles objectiveTitles;
    if (!scopes.empty())
    {
        const auto keys = roles.complete ? missionpages::ReadObjectiveTitleKeys(game, size, read) : missionpages::ObjectiveTitleKeys{};
        titles = IndexedMissionTitles(scopes, keys, objectiveTitles);
        missionpages::AddMissionTitleFallbacks(titles, roles, objectiveTitles);
    }
    size_t before = g_catalog.navs.size();
    missionpages::Add(g_catalog, scopes, titles, true, false, !session.empty() && roles.complete ? &roles : nullptr, objectiveTitles);
    if (g_catalog.navs.size() != before) BuildCategoryList();
    if (!scopes.empty() && titles.empty()) g_host.api->log(g_host.mod, "editor: mission titles unavailable; only operation bonuses shown");
}

static std::optional<missiontimer::Deployment> ReadTimerDeployment(const std::wstring& folder)
{
    return missiontimer::Decode(ReadMissionReceipt(folder, L"\\mission-timer-deployment.txt"));
}

static void LogExtractionDecision(const char* prefix, const char* status)
{
    static unsigned remaining = 128;
    if (!status || !remaining) return;
    --remaining;
    g_host.api->log(g_host.mod, "%s%s", prefix, status);
}

static void ExtractionTimerTick()
{
    static missiontimer::ScopeTrace trace;
    if (!HasGetLive() || g_host.api->size < offsetof(HfApi, game_state) + sizeof(void*) ||
        !g_host.api->game_state || !g_host.api->set_live)
    {
        LogExtractionDecision("editor: extraction ", trace.Unavailable());
        return;
    }
    static missiontimer::Layer layer;
    const bool inMission = g_host.api->game_state(g_host.mod) == HF_STATE_MISSION;
    const auto folder = inMission ? MissionReceiptDirectory() : std::wstring{};
    LogExtractionDecision("editor: extraction ", trace.Observe(inMission, !folder.empty()));
    const auto deployment = ReadTimerDeployment(folder);
    std::optional<float> preference;
    if (deployment)
    {
        const auto target = std::to_string(deployment->faction) + ":" + std::to_string(deployment->title) +
            ":" + std::to_string(deployment->difficulty);
        double value;
        if (localstats::Get(missionpages::MISSION, target, "extraction_seconds", &value) && value >= 0 && value <= 300)
            preference = static_cast<float>(value);
    }
    constexpr HfRef kNormalExtract = 148;
    const HfField field = {"StratagemDefinition", 25480438u, 84, 4, HF_TYPE_F32, __LINE__};
    const auto set = [&](std::optional<float> seconds) {
        const HfValue value = HF_F32(seconds.value_or(0.0f));
        return g_host.api->set_live(g_host.mod, kNormalExtract, &field, seconds ? &value : nullptr, 0) != 0;
    };
    const auto matches = [&](float seconds) {
        HfLiveValue live{};
        return g_host.api->get_live(g_host.mod, kNormalExtract, &field, &live) &&
            live.now.type == HF_TYPE_F32 && live.now.number == seconds;
    };
    layer.Update(deployment, preference, [&](std::optional<float> seconds) {
        return missiontimer::WriteChecked(seconds, set, matches);
    }, [](missiontimer::Outcome outcome) {
        LogExtractionDecision("editor: local extraction outcome=", missiontimer::OutcomeLabel(outcome));
    });
}

void MissionTick(ULONGLONG now)
{
    static ULONGLONG nextTimer;
    if (now >= nextTimer)
    {
        nextTimer = now + 250;
        if (!g_mainCountdownShown && MainCountdownAvailable()) g_mainCountdownShown = missionpages::EnableLaunchTimeLimits(g_catalog);
        ExtractionTimerTick();
    }
}
} // namespace editorapp

/* The loader reads this on its existing game-thread preparation pass, not from the launch thunk. A null rows
 * pointer is the allocation-free revision check, so a launch never consumes an obsolete table after an F8 edit. */
extern "C" HF_MOD_EXPORT uint32_t hf_editor_mission_countdowns(HfMissionCountdownValue* rows, uint32_t capacity, uint32_t* version)
{
    const auto next = localstats::Version();
    if (!rows) return next;
    if (*version == next) return UINT32_MAX;
    uint32_t count = 0;
    for (const auto& entry : localstats::Entries())
    {
        if (entry.category != missionpages::MISSION || entry.key != missionlimit::Key ||
            !(entry.value >= missionlimit::MinSeconds && entry.value <= missionlimit::MaxSeconds)) continue;
        const auto scope = missionlimit::DecodeTarget(entry.target);
        if (!scope) continue;
        if (count == capacity) { count = 0; break; }
        rows[count++] = {scope->faction, scope->title, scope->difficulty, static_cast<float>(entry.value)};
    }
    if (next != localstats::Version()) return UINT32_MAX;
    *version = next;
    return count;
}
