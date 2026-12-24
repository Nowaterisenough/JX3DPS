#include "team.hpp"

#include <climits>
#include <cmath>
#include <set>
#include <sstream>

#include "src/class/common/permanents.hpp"
#include "src/core/runtime/target_timeline.hpp"
#include "src/engine/config_json.hpp"

#include "catalog.hpp"
#include "effects.hpp"

namespace JX3DPS::raid {
using namespace runtime::season50;

static const Json &supportProfiles()
{
    static const auto profiles = Json::parse(SupportDefinition).at("profiles");
    return profiles;
}

const Json &Catalog()
{
    static const auto data = [] {
        Json        j     = Json::parse(Definition);
        auto &rules = j.at("rules");
        if (rules.size() != arena::Num) {
            throw std::logic_error("团队增益数量不匹配");
        }
        for (int k = 0; k < arena::Num; ++k) {
            if (arena::nativePriority(k)) rules[k]["nativePriority"] = true;
            const auto &name = rules[k].at("name").get_ref<const std::string &>();
            if (rules[k]["idx"] != k || name != arena::names[k] || rules[k]["frames"] != arena::spans[k] ||
                rules[k].value("icd", 0) != arena::lockouts[k])
            {
                throw std::logic_error("团队增益编号或时长不匹配");
            }
        }
        // One mapping drives combat, the desktop editor and the WASM catalog.
        for (const auto &[code, profile] : supportProfiles().items()) {
            for (const auto &group : profile.at("groups")) {
                for (const auto &talent : group.at("choices")) {
                    if (talent.contains("action")) {
                        for (auto &rule : j.at("rules")) {
                            if (rule.at("from") == Json::array({ code }) && rule.at("skill") == talent.at("action")) {
                                rule["actionTalentId"] = talent.at("id");
                            }
                        }
                    }
                    if (!talent.contains("effect")) {
                        continue;
                    }
                    auto &all = j.at("rules");
                    auto  it  = std::ranges::find_if(all, [&](const Json &rule) {
                        return rule.at("k") == talent.at("effect") && rule.at("from") == Json::array({ code });
                    });
                    if (it == all.end()) {
                        throw std::logic_error("辅助奇穴与团队增益不匹配");
                    }
                    (*it)["talentId"] = talent.at("id");
                }
            }
        }
        j["roles"] = j.at("support");
        for (auto &b : Books()) {
            const bool hasPhysicalHit = std::ranges::any_of(b.hits, [](const auto &hit) {
                return hit.physical && !hit.fixed_equipment_damage &&
                       (hit.channel || hit.weapon || hit.fixed || !hit.rank_channels.empty());
            });
            j["roles"][b.code]        = {
                { "hasPhysicalHit", hasPhysicalHit                               },
                { "role",           "dps"                                        },
                { "name",           b.name                                       },
                { "sect",           b.info.faction                               },
                { "kind",           b.info.damage == "Physics" ? "外功" : "内功" }
            };
        }
        return j;
    }();
    return data;
}

bool MatchesSchool(const Json &rule, const Json &role)
{
    // Mixed schools can have physical weapon hits despite their magic attack panel.
    return role.at("role") != "dps" || !rule.contains("kind") || rule.at("kind").is_null() ||
           rule.at("kind") == role.at("kind") || (rule.value("targetDefense", false) && role.value("hasPhysicalHit", false));
}

namespace {
std::string codeOf(const Json &p)
{
    return p.at("code").get<std::string>();
}

bool output(const Json &p)
{
    return Find(codeOf(p));
}

bool contains(const Json &v, const Json &key)
{
    return std::find(v.begin(), v.end(), key) != v.end();
}

bool permits(const Json &p, const Json &cfg, const Json &o, const Json &rule, const std::string &key)
{
    if (rule.contains("requiredTalent") && !contains(cfg.at("talents"), rule.at("requiredTalent"))) {
        return false;
    }
    if (rule.contains("selfOnlyTalent") && contains(cfg.at("talents"), rule.at("selfOnlyTalent"))) {
        return false;
    }
    if (rule.contains("actionTalentId") && !o.value("talentAction", 1)) {
        return false;
    }
    if (p.at("code") == "mz") {
        int mode = o.at("prayer");
        if (key == "sheng") {
            return mode == 1;
        }
        if (key == "normal") {
            return mode == 0 || mode == 3;
        }
        if (key == "jie") {
            return o.at("flame") == 0;
        }
    }
    if (key == "mist") return !o.value("piao", 1);
    if (key == "gu" || key == "pozhen") return (key == "pozhen") == bool(o.value("pozhen", 0));
    if (p.at("code") == "tl" && (key == "jing" || key == "feng")) {
        return (key == "jing") == bool(o.at("wind").get<int>());
    }
    return true;
}

// Named slots win over stale derived switches in imported files. Missing
// slot lists are legacy saves and retain their explicit control values.
void applySupportTalents(const Json &profile, const Json &ids, Json &opt)
{
    if (ids.empty()) {
        return;
    }
    for (const auto &group : profile.at("groups")) {
        for (const auto &choice : group.at("choices")) {
            if (choice.contains("field")) {
                opt[choice.at("field").get<std::string>()] = 0;
            }
        }
    }
    for (const auto &group : profile.at("groups")) {
        for (const auto &choice : group.at("choices")) {
            const bool selected = contains(ids, choice.at("id"));
            if (choice.contains("action")) {
                opt["talentAction"] = int(selected);
            } else if (selected && choice.contains("field")) {
                opt[choice.at("field").get<std::string>()] = choice.at("value");
            }
        }
    }
}

void require(bool pass, const char *reason)
{
    if (!pass) {
        throw std::invalid_argument(reason);
    }
}

// A saved slot selection is authoritative. Legacy files only contain names.
Json outputTalents(const Json &p)
{
    const auto ids = p.find("talentIds");
    static const auto profiles = Json::parse(TalentDefinition).at("profiles");
    const auto &profile = profiles.at(codeOf(p));
    const auto &slots = profile.at("slot_groups");
    const auto *book = Find(codeOf(p));
    if (ids == p.end() || (ids->is_array() && ids->empty())) {
        const auto &names = p.at("tal");
        require(names.is_array() && names.size() <= slots.size(), "输出奇穴数量无效");
        std::vector<bool> used(slots.size());
        std::set<std::string> seen;
        for (const auto &name : names) {
            require(name.is_string() && seen.insert(name.get<std::string>()).second, "输出奇穴重复或无效");
            size_t i = 0;
            for (; i < slots.size(); ++i) {
                if (used[i]) continue;
                const auto &choices = profile.at("groups").at(slots[i].get<size_t>()).at("choices");
                if (std::ranges::any_of(choices, [&](const auto &entry) { return entry.at("name") == name; })) break;
            }
            if (i == slots.size() || !std::ranges::contains(book->talents, name.get_ref<const std::string &>()))
                throw std::invalid_argument(std::to_string(p.at("id").get<int>()) + " 号位 · 奇穴冲突或无效 · " + name.get<std::string>());
            used[i] = true;
        }
        return names;
    }
    require(ids->is_array() && ids->size() == slots.size(), "输出奇穴重数无效");
    auto selected = Json::array();
    for (size_t i = 0; i < ids->size(); ++i) {
        const auto &id = ids->at(i);
        require(id.is_string(), "输出奇穴编号无效");
        if (id == "") continue;
        const auto &options = profile.at("groups").at(slots[i].get<size_t>()).at("choices");
        const auto choice = std::ranges::find_if(options, [&](const auto &entry) { return entry.at("id") == id; });
        require(choice != options.end(), "输出奇穴编号或重数无效");
        const auto &name = choice->at("name");
        require(!contains(selected, name) && std::ranges::contains(book->talents, name.get_ref<const std::string &>()),
                "输出奇穴重复或尚未支持");
        selected.push_back(name);
    }
    static const std::array<std::pair<std::string_view, std::string_view>, 23> dependencies{{
        {"抟空", "梦悠"}, {"风驰", "梦悠"}, {"日月耀临", "日月同辉"}, {"双曜转辉", "日月同辉"},
        {"日月齐光", "日月同辉"}, {"明焰续夜", "日月同辉"}, {"崇光斩恶", "日月同辉"},
        {"箭穿七札", "百里追魂"}, {"辟易", "横断山河"}, {"登锋", "崩血"},
        {"迸甲", "阵云结晦"}, {"朔荒", "阵云结晦"}, {"知微", "踏斗"}, {"连极阵", "踏斗"},
        {"涣衍", "裂海横天"}, {"洄涛", "裂海横天"}, {"滔天", "裂海横天"}, {"连珠", "聚势摧霆"},
        {"众嗔", "业因"}, {"一彻", "玄门"}, {"风逝", "玄门"}, {"夜征", "龙驭"}, {"同尘", "浮生"}
    }};
    for (const auto &[child, core] : dependencies) {
        if (contains(selected, child) && !contains(selected, core))
            throw std::invalid_argument("奇穴依赖缺失：" + std::string(child) + " 需要 " + std::string(core));
    }
    return selected;
}

int number(const Json &v, int lo, int hi)
{
    require(v.is_number_integer() && v >= lo && v <= hi, "数值超出范围");
    return v.get<int>();
}

double distance(const Json &l, const Json &r)
{
    return std::hypot(l.at("x").get<double>() - r.at("x").get<double>(), l.at("y").get<double>() - r.at("y").get<double>());
}
} // namespace

const Json &SupportFoods(bool tank)
{
    static const auto foods = [] {
        std::array<Json, 2> result{ Json::object(), Json::object() };
        // Support books use the season's shared food and medicine entries.
        // Only stats which affect their modeled skills are selectable.
        Book                book{};
        for (const auto &v : PermanentOptions(book)) {
            if (v.category == "阵法") {
                continue;
            }
            const auto stat = [&](const char *key) {
                auto it = v.stats.find(key);
                return it == v.stats.end() ? 0 : int(it->second);
            };
            for (int i = 0; i < 2; ++i) {
                const int primary = stat("major") + stat(i ? "体质" : "根骨");
                const int haste   = stat("haste");
                if (primary || haste) {
                    result[i][v.category][v.name] = {
                        { "primary", primary },
                        { "haste",   haste   },
                        { "icon",    v.icon  }
                    };
                }
            }
        }
        return result;
    }();
    return foods[tank];
}

Json SupportBookOptions(const std::string &code, const Json &ids)
{
    const auto &profiles = supportProfiles();
    require(ids.is_array(), "辅助秘籍列表无效");
    std::set<int> remaining;
    for (const auto &id : ids) {
        require(id.is_number_integer() && id > 0 && id <= INT_MAX && remaining.insert(id.get<int>()).second, "辅助秘籍编号无效或重复");
    }
    Json values = Json::object();
    for (const auto &[name, options] : profiles.at(code).at("books").items()) {
        int count = 0;
        for (const auto &entry : options) {
            const bool selected = remaining.erase(entry.at("id").get<int>()) != 0;
            if (selected && ++count > 4) {
                throw std::invalid_argument(name + "最多选择四本秘籍");
            }
            const auto field = entry.value("field", "");
            if (!field.empty()) {
                values[field] = values.value(field, 0) + (selected ? entry.at("value").get<int>() : 0);
            }
        }
    }
    require(remaining.empty(), "存在不适用于该心法的秘籍");
    return values;
}

static void upgradeTankCrit(const std::string &code, Json &opt)
{
    const auto &fields = Catalog().at("fieldsBy").at(code);
    for (const auto key : { "tankCrit", "swingCrit" }) {
        if (fields.contains(key) && !opt.contains(key)) opt[key] = fields.at(key).at("initial");
    }
}

Json SupportOptions(const Json &p)
{
    auto        opt     = p.at("opt");
    const auto &profile = supportProfiles().at(codeOf(p));
    upgradeTankCrit(codeOf(p), opt);
    // Legacy presets had no slot list. A saved list, even with all slots
    // cleared, takes precedence over stale or hand-edited derived options.
    const auto  ids     = p.find("talentIds");
    const bool  legacy  = ids == p.end() || (ids->is_array() && ids->empty());
    const auto &slots   = profile.at("slot_groups");
    if (!legacy) {
        require(ids->is_array() && ids->size() == slots.size(), "辅助奇穴重数无效");
        std::set<std::string> selected;
        for (size_t i = 0; i < slots.size(); ++i) {
            const auto &id = ids->at(i);
            require(id.is_string(), "辅助奇穴编号无效");
            if (id == "") {
                continue;
            }
            const auto &choices = profile.at("groups").at(slots[i].get<size_t>()).at("choices");
            require(std::ranges::any_of(choices, [&](const Json &q) { return q.at("id") == id; }) &&
                        selected.insert(id.get<std::string>()).second,
                    "辅助奇穴重数错误或重复选择");
        }
        applySupportTalents(profile, *ids, opt);
    }
    for (const auto &rule : Catalog().at("rules")) {
        if (rule.contains("talentId") && contains(rule.at("from"), codeOf(p))) {
            opt[rule.at("k").get<std::string>()] = int(legacy || contains(*ids, rule.at("talentId")));
        }
    }
    if (codeOf(p) == "xs" && legacy) opt["qibao"] = 0;
    if (p.contains("supportBooks")) {
        const auto values = SupportBookOptions(codeOf(p), p.at("supportBooks"));
        for (const auto &[field, value] : values.items()) {
            if (opt.contains(field) && opt.at(field) != value) {
                throw std::invalid_argument(Catalog().at("roles").at(codeOf(p)).at("name").get<std::string>() +
                                            "的秘籍与技能参数不一致，请检查秘籍选择");
            }
            opt[field] = value;
        }
    }
    if (!p.contains("permanents")) {
        return opt;
    }
    require(p["permanents"].is_object(), "辅助消耗品格式错误");
    auto &foods = SupportFoods(Catalog().at("roles").at(codeOf(p)).at("role") == "tank");
    for (const auto &[category, name] : p.at("permanents").items()) {
        if (category == "阵法") {
            continue;
        }
        require(name.is_string() && foods.contains(category) && foods.at(category).contains(name.get<std::string>()),
                "辅助成员的消耗品不可用");
        const auto &bonus = foods.at(category).at(name.get<std::string>());
        for (auto k : { "primary", "haste" }) {
            opt[k] = opt.at(k).get<int>() + bonus.at(k).get<int>();
        }
    }
    return opt;
}

Json Member(std::string code, int id)
{
    const auto &d = Catalog();
    Json        p = {
        { "id",    id             },
        { "code",  code           },
        { "name",  ""             },
        { "delay", 0              },
        { "x",     0              },
        { "y",     0              },
        { "block", 100            },
        { "opt",   Json::object() },
        { "emit",  Json::object() }
    };
    if (auto b = Find(code)) {
        const auto cfg = engine::Scenario(code);
        p["macro"]     = b->default_macro;
        p["stats"]     = cfg.attributes;
        p["tal"]       = cfg.talents;
        p["recipes"]   = cfg.recipes;
        p["equipment"] = cfg.equipment;
        p["food"]      = false;
    } else {
        p["macro"] = d.at("supportMacros").at(code);
        p["opt"]   = {
            { "primary", d.at("roles").at(code).at("role") == "tank" ? 9600 : 4500 },
            { "target",  0                                                         },
            { "haste",   0                                                         }
        };
        for (auto &[k, v] : d.at("fieldsBy").at(code).items()) {
            p["opt"][k] = v.at("initial");
        }
    }
    for (auto &r : d.at("rules")) {
        if (contains(r.at("from"), code)) {
            p["emit"][r.at("k").get<std::string>()] = {
                { "enabled", r.value("defaultEnabled", true) },
                { "scope", r.value("scope", "raid") },
                { "stacks", 100 }
            };
        }
    }
    return p;
}

Json FromSolo(const Config &cfg, std::string macro, int id)
{
    auto p         = Member(std::string(cfg.book->code), id);
    p["macro"]     = std::move(macro);
    p["stats"]     = cfg.attributes;
    p["tal"]       = cfg.talents;
    p["recipes"]   = cfg.recipes;
    p["equipment"] = cfg.equipment;
    p["delay"]     = cfg.delay;
    auto food      = cfg.permanents;
    food.erase("阵法");
    p["permanents"] = food;
    p["precombat"]  = cfg.precombat;
    if (cfg.initial_qidian) {
        p["initial_qidian"] = *cfg.initial_qidian;
    }
    if (cfg.gear_score) {
        p["gear_score"] = *cfg.gear_score;
    }
    if (cfg.base_major) {
        p["base_major"] = *cfg.base_major;
    }
    return p;
}

Json Preset(int index)
{
    auto              &d = Catalog();
    std::istringstream list(d.at("presetCodes").at(index).get<std::string>());
    Json               party = Json::array();
    std::array<int, 5> leaders{};
    for (int i = 0; i < Size; ++i) {
        std::string code;
        list >> code;
        party.push_back(Member(code, i + 1));
        if (i % 5 == 0) {
            leaders[i / 5] = i + 1;
        }
    }
    if (index == 3) {
        auto gate = [&](int slot, std::string token, std::string replacement) {
            auto &text = party[slot]["macro"].get_ref<std::string &>();
            auto  pos  = text.find(token);
            if (pos != std::string::npos) {
                text.replace(pos, token.size(), replacement);
            }
        };
        gate(1, "/cast 朝圣言", "/cast [buff:团·仙王蛊鼎] 朝圣言");
        gate(6, "/use 风·灭虚", "/use [buff:团·圣浴明心] 风·灭虚");
    }
    return {
        { "title",     d.at("presetNames").at(index) },
        { "party",     party                         },
        { "leaders",   leaders                       },
        { "sec",       300                           },
        { "count",     1000                          },
        { "seed",      42                            },
        { "level",     54                            },
        { "shield",    6592                          },
        { "dist",      4                             },
        { "phases",    Json::array()                 },
        { "mechanics", Json::array()                 },
        { "resist",    0                             },
        { "shared",    true                          }
    };
}

void SwapMembers(Json &team, int a, int b)
{
    auto &party   = team.at("party");
    auto &leaders = team.at("leaders");
    if (a / 5 != b / 5) {
        const auto replace = [&](int out, int in) {
            auto &id = leaders.at(out / 5);
            if (id == party.at(out).at("id")) {
                id = party.at(in).at("id");
            }
        };
        replace(a, b);
        replace(b, a);
    }
    std::swap(party.at(a), party.at(b));
}

void UpgradeFormations(Json &t)
{
    auto &party   = t.at("party");
    auto &leaders = t.at("leaders");
    require(party.is_array() && party.size() == Size && leaders.is_array() && leaders.size() == 5, "需要 5 个小队、25 名成员");
    for (int g = 0; g < 5; ++g) {
        if (leaders[g] == 0) {
            leaders[g] = party[g * 5].at("id");
        }
    }
    for (auto &p : party) {
        auto &effects = p.at("emit");
        if (output(p)) {
            p["tal"] = outputTalents(p);
        } else {
            upgradeTankCrit(codeOf(p), p.at("opt"));
            if (p.contains("talentIds")) {
                applySupportTalents(supportProfiles().at(codeOf(p)), p.at("talentIds"), p.at("opt"));
            }
        }
        for (auto &r : Catalog().at("rules")) {
            if (r.contains("selfOnlyTalent") && contains(r.at("from"), p.at("code"))) {
                auto &setting = effects.at(r.at("k").get<std::string>());
                if (setting.at("scope") == "raid") {
                    setting["scope"] = "party";
                }
            }
            if (r.contains("inherits") && contains(r.at("from"), p.at("code"))) {
                const auto key = r.at("k").get<std::string>();
                if (!effects.contains(key)) effects[key] = effects.at(r.at("inherits").get<std::string>());
            }
            if ((r.at("form") == true || r.contains("requiredTalent")) && contains(r.at("from"), p.at("code"))) {
                const auto k = r.at("k").get<std::string>();
                if (!effects.contains(k)) {
                    effects[k] = {
                        { "enabled", r.value("defaultEnabled", true) },
                        { "scope", r.at("scope") },
                        { "stacks", 100 }
                    };
                }
            }
        }
    }
}

void Validate(const Json &t)
{
    auto &party   = t.at("party");
    auto &leaders = t.at("leaders");
    require(party.is_array() && party.size() == Size && leaders.is_array() && leaders.size() == 5, "需要 5 个小队、25 名成员");
    int secs = number(t.at("sec"), 1, 1800);
    number(t.at("level"), 50, 54);
    number(t.at("count"), 1, MaxRounds);
    number(t.at("shield"), 0, 100000);
    if (t.contains("resist")) {
        number(t.at("resist"), 0, 100);
    }
    if (t.contains("mechanics")) {
        const auto &events = t.at("mechanics");
        require(events.is_array() && events.size() <= 4096, "首领事件无效");
        for (const auto &ev : events) {
            require(ev.is_array() && ev.size() == 3, "首领事件格式错误");
            const int frame = number(ev.at(0), 0, secs * 16 - 1);
            if (ev.at(1) == "定身") {
                number(ev.at(2), 1, secs * 16 - frame);
            } else {
                require(ev.at(1) == "受击" || ev.at(1) == "被会心" || ev.at(1) == "闪避", "首领事件类型无效");
                number(ev.at(2), 1, 25);
            }
        }
    }
    require(t.at("seed").is_number_integer() && t.at("seed") >= 0 && t.at("seed") <= UINT32_MAX, "种子无效");
    require(t.at("title").is_string() && t.at("shared").is_boolean() && t.at("dist").is_number() && t.at("dist") >= 0 &&
                t.at("dist") <= 100,
            "团队参数无效");
    int at = 0;
    require(t.at("phases").is_array(), "首领阶段应为数组");
    require(t.at("phases").size() <= runtime::MaximumTargetEvents, "首领气血阶段不能超过 256 段");
    for (auto &phase : t.at("phases")) {
        require(phase.is_array() && phase.size() == 2, "首领气血阶段格式错误");
        require(phase[0].is_number_integer() && phase[0] > at && phase[0] < secs, "首领气血阶段须从第 1 秒起按时间递增，并早于战斗结束");
        at = phase[0].get<int>();
        require(phase[1].is_number() && phase[1] >= 1 && phase[1] <= 100, "首领气血须在 1% 至 100% 之间");
    }
    std::set<int> seen;
    bool          hasDps = false;
    int           seat   = 0;
    for (auto &p : party) {
        ++seat;
        const auto code = codeOf(p);
        require(seen.insert(number(p.at("id"), 1, 25)).second && Catalog().at("roles").contains(code), "成员编号重复或心法未知");
        require(p.at("macro").is_string() && p.at("macro").get_ref<const std::string &>().size() <= 65536 &&
                    p.at("name").is_string(),
                "成员名称或宏无效");
        number(p.at("delay"), 0, 160);
        require(p.at("opt").is_object() && p.at("emit").is_object(), "成员增益配置无效");
        for (auto k : { "x", "y" }) {
            require(p.at(k).is_number() && std::abs(p.at(k).get<double>()) <= 100, "成员位置超出范围");
        }
        for (auto &r : Catalog().at("rules")) {
            if (contains(r.at("from"), code)) {
                if ((r.contains("requiredTalent") || r.contains("inherits")) && !p.at("emit").contains(r.at("k").get<std::string>())) continue;
                auto &e = p.at("emit").at(r.at("k").get<std::string>());
                require(e.at("enabled").is_boolean() && e.at("scope").is_string(), "增益设置无效");
            }
        }
        if (!output(p)) {
            auto &opt = p.at("opt");
            number(opt.at("primary"), 0, 100000);
            number(opt.at("haste"), 0, 100000);
            number(opt.at("target"), 0, 25);
            for (auto key : { "needleBooks", "longBooks", "shortBooks", "slamBooks" }) {
                number(opt.value(key, Json(0)), 0, 2);
            }
            number(opt.value("silkBooks", Json(0)), 0, 1);
            number(opt.value("harmonyBooks", Json(0)), 0, 3);
            number(opt.value("talentAction", Json(1)), 0, 1);
            try {
                const auto effective = SupportOptions(p);
                if (code == "tg" && effective.at("fort") == 0) {
                    require(opt.at("block") <= 100, "铁骨衣未选坚韧时，初始格挡值不能超过 100");
                }
            } catch (const std::invalid_argument &e) {
                throw std::invalid_argument(std::to_string(seat) + " 号位 · " + e.what());
            }
            for (auto &[key, f] : Catalog().at("fieldsBy").at(code).items()) {
                if ((key == "tankCrit" || key == "swingCrit") && !opt.contains(key)) continue; // Legacy saves use the catalog default.
                auto value = number(opt.at(key), f.at("min"), f.at("max"));
                if (f.contains("values")) {
                    require(contains(f.at("values"), value), "秘籍选择无效");
                }
            }
        } else {
            hasDps = true;
            for (const auto *key : { "attack_base", "attack_by_class", "weapon", "crit", "crit_power", "overcome", "strain", "haste" })
            {
                number(p.at("stats").at(key), 0, 1000000);
            }
            require(p.at("stats").is_object() && p.at("food").is_boolean() && p.at("tal").is_array() &&
                        p.at("recipes").is_array() && p.at("equipment").is_array(),
                    "输出配置无效");
        }
    }
    require(hasDps, "至少需要一名输出成员");
    for (int i = 0; i < 5; i++) {
        int id = number(leaders[i], 1, 25);
        require(std::any_of(party.begin() + 5 * i,
                            party.begin() + 5 * i + 5,
                            [&](auto &p) { return p.at("id") == id && Catalog().at("formations").contains(codeOf(p)); }),
                "阵眼必须是本队可用成员");
    }
}

Json Request(const Json &t, int excludeId, int excludeEffect)
{
    Validate(t);
    auto &d     = Catalog();
    auto &party = t.at("party");
    Json  input = {
        { "sec", t.at("sec") },
        { "mechanics", t.value("mechanics", Json::array()) },
        { "party", Json::array() }
    };
    Json phases = Json::array();
    for (auto &ph : t.at("phases")) {
        phases.push_back({
            { "frame", 16 * ph.at(0).get<int>()                      },
            { "life",  int(std::round(100 * ph.at(1).get<double>())) }
        });
    }
    std::array<std::string, 5> formations;
    if (t.at("shared").get<bool>()) {
        for (int i = 0; i < Size; ++i) {
            int id = party[i].at("id");
            if (t.at("leaders")[i / 5] == id && !(excludeId == id && excludeEffect < 0)) {
                formations[i / 5] = d.at("formations").at(codeOf(party[i])).at("label").get<std::string>();
            }
        }
    }
    for (int i = 0; i < Size; ++i) {
        auto      &p      = party[i];
        auto       code   = codeOf(p);
        int        id     = p.at("id");
        const auto opt    = output(p) ? p.at("opt") : SupportOptions(p);
        bool       leader = !formations[i / 5].empty() && t.at("leaders")[i / 5] == id;
        Json       cfg    = {
            { "delay",         p.at("delay")                                                                                                },
            { "raid_full",     false                                                                                                        },
            { "target_events", phases                                                                                                       },
            { "target",
             { { "level", t.at("level") }, { "shield", t.at("shield") }, { "life", 1 }, { "distance", t.at("dist") }, { "vulnerable", 0 } } }
        };
        if (auto book = Find(code)) {
            cfg["attributes"] = p.at("stats");
            cfg["talents"]    = outputTalents(p);
            cfg["recipes"]    = p.at("recipes");
            cfg["equipment"]  = p.at("equipment");
            for (auto k : { "base_major", "gear_score", "initial_qidian", "precombat", "permanents" }) {
                if (p.contains(k)) {
                    cfg[k] = p.at(k);
                }
            }
            if (p.at("food") == true) {
                cfg["permanents"] = FullRaidPermanents(*book);
            }
            if (cfg.contains("permanents")) {
                cfg["permanents"].erase("阵法");
            }
        } else {
            cfg["attributes"] = {
                { "haste", opt.at("haste") }
            };
            if (d.at("roles").at(code).at("role") == "tank") {
                cfg["attributes"]["crit_basis_points"] = opt.at("tankCrit").get<int>() * 100;
            }
        }
        int         focus = 0, nearby = 0, close = 0;
        const Json *target = nullptr;
        for (int n = 0; n < Size; n++) {
            auto     &m   = party[n];
            const int bit = 1 << (m.at("id").get<int>() - 1);
            const auto focusId = opt.value("target", 0);
            if (code == "ys") {
                // 旧云裳方案没有指定上元目标，保留自疗。显式目标可为任意友方。
                if (m.at("id") == (focusId ? focusId : id)) target = &m;
            } else if (output(m) && (!target || focusId == m.at("id"))) {
                target = &m;
            }
            if (distance(p, m) <= 15) {
                close |= bit;
            }
            if (n / 5 == i / 5) {
                nearby |= bit;
            }
        }
        if (target && distance(p, *target) <= 20) {
            focus = 1 << (target->at("id").get<int>() - 1);
        }
        Json out = Json::array();
        for (auto &r : d.at("rules")) {
            std::string k         = r.at("k");
            int         key       = r.at("idx");
            bool        formation = r.at("form");
            if (!t.at("shared").get<bool>() || !contains(r.at("from"), code) || !permits(p, cfg, opt, r, k) ||
                (r.contains("talentId") && opt.at(k) == 0) || (formation && !leader) ||
                (excludeId == id && (excludeEffect == -1 || excludeEffect == key)) ||
                (excludeId == AllProviders && excludeEffect == key && arena::sharedEffect(key)))
            {
                continue;
            }
            // A legacy file may predate an optional talent and its output toggle.
            if (r.contains("requiredTalent") && !p.at("emit").contains(k)) continue;
            const auto &effects = p.at("emit");
            const auto &setting = effects.at(effects.contains(k) ? k : r.at("inherits").get<std::string>());
            if (!setting.at("enabled").get<bool>()) {
                continue;
            }
            const std::string scope     = formation ? r.at("scope") : setting.at("scope");
            // A saved recipient filter can narrow a party skill, never widen it.
            const bool        partyOnly = r.value("scope", "") == "party";
            auto             &center    = k == "meng" && target ? *target : p;
            int               mask = 0, pool = 0;
            for (int j = 0; j < Size; ++j) {
                auto       &m    = party[j];
                auto        c    = codeOf(m);
                const auto &role = d.at("roles").at(c);
                int         who  = m.at("id");
                if ((who == id && !formation) || (partyOnly && j / 5 != i / 5)) {
                    continue;
                }
                if (formation && scope == "self" && who != id) {
                    continue;
                }
                if ((k == "piao" || k == "mist" || k == "zhonghe") && !output(m)) {
                    continue;
                }
                if (!MatchesSchool(r, role)) {
                    continue;
                }
                if (r.at("radius") != 0 && distance(center, m) > r.at("radius").get<double>()) {
                    continue;
                }
                if (!formation && scope != "raid" && !(scope == "party" && i / 5 == j / 5) &&
                    scope != "g" + std::to_string(j / 5) && scope != "p" + std::to_string(who))
                {
                    continue;
                }
                mask |= 1 << (who - 1);
                pool += output(m);
            }
            int divisor = r.at("divisor");
            // 虚弱为同名两档。高档结束后仍可回落至未过期的普通来源。
            const int rank = k == "xu" && code == "tg" && opt.value("shubian", 0) ? 2 : 1;
            out.push_back({ key, mask, divisor ? std::min(100, opt.at("primary").get<int>() / divisor) : rank, pool });
        }
        input["party"].push_back({
            { "id", id },
            { "code", code },
            { "name", d.at("roles").at(code).at("name") },
            { "sect", d.at("roles").at(code).at("sect") },
            { "macro", p.at("macro") },
            { "config", cfg },
            { "seed", t.at("seed").get<uint64_t>() + (id - 1) * 1000003ULL },
            { "focusMask", focus },
            { "nearMask", nearby },
            { "mask15", close },
            { "leader", leader },
            { "resist", t.value("resist", 0) },
            { "formation", formations[i / 5] },
            { "opt", opt },
            { "out", out }
        });
    }
    return input;
}
} // namespace JX3DPS::raid
