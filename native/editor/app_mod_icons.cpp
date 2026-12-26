/* The icon files in a mod's folder, by the resource its hellforge-data.json builds from them. */
#include "app_internal.h"

namespace editorapp
{
/* The resource of that name with an icon in a mod's data (its patches' resources), or nullptr. */
static const hfjson::Value* IconResource(const hfjson::Value& data, const std::string& resource)
{
    const hfjson::Value* patches = data.Find("patches");
    if (patches == nullptr) return nullptr;
    for (const hfjson::Value& p : patches->items)
        if (const hfjson::Value* resources = p.Find("resources"))
            for (const hfjson::Value& r : resources->items)
                if (r.GetString("name") == resource && !r.GetString("icon").empty()) return &r;
    return nullptr;
}

/* An icon's file in the mod's folder (its slashes Windows'), or "" when its path leaves the folder. */
static std::wstring IconPath(const std::wstring& root, const std::string& icon)
{
    std::wstring file = hfjson::Wide(icon);
    for (wchar_t& c : file) if (c == L'/') c = L'\\';
    return file.find(L"..") == std::wstring::npos ? root + L"\\" + file : L"";
}

/* The PNG a mod's data builds an icon resource from (its hellforge-data.json: {"icon": file, "name": resource}), or "". */
std::wstring IconFile(const std::string& folder, const std::string& resource)
{
    std::string text, why;
    hfjson::Value data;
    std::wstring root = hfjson::Wide(folder);
    if (!hfjson::ReadFile(root + L"\\hellforge-data.json", &text) || !hfjson::Parse(text, &data, &why)) return L"";
    const hfjson::Value* r = IconResource(data, resource);
    return r != nullptr ? IconPath(root, r->GetString("icon")) : L"";
}
} // namespace editorapp
