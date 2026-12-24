#include <charconv>
#include <cmath>

#include "Core/NLine.h"
#include "Core/CompileState.h"
#include "Core/ModLine.h"

#include "Utilities/Algorithm.h"
#include "Utilities/ConditionSyntax.h"

namespace ns = nemesis::syntax;

nemesis::NLine::NLine(const nemesis::NLine& nline)
{
    Value = std::make_unique<nemesis::Line>(*nline.Value);

    for (auto& each : nline.ModLines)
    {
        ModLines[each.first] = each.second->Clone();
    }

    for (auto& modifier_list : nline.Modifiers)
    {
        for (auto& each : modifier_list.second)
        {
            Modifiers[modifier_list.first].emplace_back(each);
        }
    }
}

nemesis::NLine::NLine(const std::string& expression,
                      size_t linenum,
                      const std::filesystem::path& filepath,
                      const nemesis::SemanticManager& manager)
{
    Value = std::make_unique<nemesis::Line>(expression, linenum, filepath);

    if (expression.find('$') == NOT_FOUND && expression.find("numelements=\"") == NOT_FOUND) return;

    Modifiers = LineModifierFactory::BuildModifiers(expression, linenum, filepath, manager);
}

nemesis::NLine::NLine(const nemesis::Line& line, const nemesis::SemanticManager& manager)
{
    Value = std::make_unique<nemesis::Line>(
        line, line.GetLineNumber(), line.GetFilePathPtr()->shared_from_this());

    if (line.find('$') == NOT_FOUND && line.find("numelements=\"") == NOT_FOUND) return;

    Modifiers = LineModifierFactory::BuildModifiers(line, line.GetLineNumber(), line.GetFilePath(), manager);
}

void nemesis::NLine::CompileTo(DeqNstr& lines, nemesis::CompileState& state) const
{
    try
    {
        if (!ModLines.empty())
        {
            const auto& mods = state.GetSelectedMods();

            for (const auto& mod : mods)
            {
                auto modline = ModLines.find(mod);

                if (modline == ModLines.end()) continue;

                modline->second->CompileTo(lines, state);
                return;
            }
        }

        if (!Value || Value->find(ns::DeleteLine()) != NOT_FOUND) return;

        if (Modifiers.empty())
        {
            auto& line = lines.emplace_back(*Value);
            state.RaiseAddLineEvent(line, *this);
            return;
        }

        thread_local VecStr tokens;
        const size_t val_len = Value->length();
        tokens.resize(val_len);

        for (size_t i = 0; i < val_len; ++i)
        {
            tokens[i].assign(1, (*Value)[i]);
        }

        for (const auto& modifier_list : Modifiers)
        {
            for (const auto& mod : modifier_list.second)
            {
                mod->Apply(tokens, state);
            }
        }

        std::string merged;
        merged.reserve(val_len + 16);

        for (size_t i = 0; i < val_len; ++i)
        {
            merged.append(tokens[i]);
        }

        if (merged.find(ns::DeleteLine()) != NOT_FOUND) return;

        auto& line_ref = lines.emplace_back(merged, Value->GetLineNumber(), Value->GetFilePathPtr());
        state.RaiseAddLineEvent(line_ref, *this);
    }
    catch (const nemesis::Exception&)
    {
        throw;
    }
    catch (const std::exception& ex)
    {
        throw nemesis::NObjectException(std::string(ex.what())
                                        + " (Line: " + std::to_string(Value->GetLineNumber())
                                        + ", File: " + nemesis::to_utf8_string(Value->GetFilePath()) + ")");
    }
}

void nemesis::NLine::SerializeTo(DeqNstr& lines) const
{
    nemesis::Line value = Value ? *Value : nemesis::Line(ns::DeleteLine());

    if (ModLines.empty())
    {
        lines.emplace_back(value);
        return;
    }

    for (auto& modline : ModLines)
    {
        modline.second->SerializeTo(lines);
    }

    lines.emplace_back(value + ns::Spaces() + ns::LowerOriginal());
}

UPtr<nemesis::NObject> nemesis::NLine::CloneNObject() const
{
    return Clone();
}

UPtr<nemesis::NLine> nemesis::NLine::Clone() const
{
    return UPtr<nemesis::NLine>(new nemesis::NLine(*this));
}

void nemesis::NLine::MatchAndUpdate(const nemesis::NLine& nline)
{
    if (!nline.Value || *Value != *nline.Value)
    {
        throw nemesis::NObjectException(
            "Template update line to line to does not match (Line: "
            + (!nline.Value ? "???" : std::to_string(nline.Value->GetLineNumber()))
            + ", File: " + nemesis::to_utf8_string(nline.Value->GetFilePath()) + ")");
    }

    if (nline.ModLines.empty()) return;

    for (auto& mod_line : nline.ModLines)
    {
        ModLines[mod_line.first] = mod_line.second->Clone();
    }
}

namespace
{
    bool IsStrictSignedInt(std::string_view sv)
    {
        if (sv.empty()) return false;

        size_t i = (sv[0] == '-') ? 1 : 0;

        if (i == sv.size()) return false;

        for (; i < sv.size(); ++i)
        {
            if (sv[i] < '0' || sv[i] > '9') return false;
        }

        return true;
    }

    bool IsSymbolicIdMacro(std::string_view sv)
    {
        if (sv.size() < 6 || sv.substr(0, 2) != "$@" || sv.substr(sv.size() - 2) != "]$") return false;

        size_t lb = sv.find('[');

        if (lb == NOT_FOUND || lb < 4) return false;

        std::string_view kind = sv.substr(2, lb - 2);
        return kind == "EventID" || kind == "VariableID" || kind == "AttributeID" || kind == "PropertyID"
               || kind == "CharacterPropertyID";
    }

    bool IsMacroEquivalentLine(std::string_view a, std::string_view b)
    {
        size_t min_len = std::min(a.size(), b.size());
        size_t prefix  = 0;

        while (prefix < min_len && a[prefix] == b[prefix])
        {
            ++prefix;
        }

        size_t suffix = 0;

        while (suffix < (min_len - prefix) && a[a.size() - 1 - suffix] == b[b.size() - 1 - suffix])
        {
            ++suffix;
        }

        std::string_view mid_a = a.substr(prefix, a.size() - prefix - suffix);
        std::string_view mid_b = b.substr(prefix, b.size() - prefix - suffix);

        return (IsStrictSignedInt(mid_a) && IsSymbolicIdMacro(mid_b))
               || (IsSymbolicIdMacro(mid_a) && IsStrictSignedInt(mid_b));
    }

    bool IsFloatEquivalentLine(std::string_view a, std::string_view b)
    {
        auto trim = [](std::string_view sv)
        {
            while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
            while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) sv.remove_suffix(1);
            return sv;
        };

        a = trim(a);
        b = trim(b);

        if (a.empty() || b.empty()) return false;

        float fa = 0.0f;
        float fb = 0.0f;
        auto [pa, eca] = std::from_chars(a.data(), a.data() + a.size(), fa);
        auto [pb, ecb] = std::from_chars(b.data(), b.data() + b.size(), fb);

        return eca == std::errc{} && ecb == std::errc{} && pa == a.data() + a.size()
               && pb == b.data() + b.size() && std::isfinite(fa) && std::isfinite(fb) && fa == fb;
    }

    bool IsNumelementEquivalentLine(std::string_view a, std::string_view b)
    {
        constexpr std::string_view needle = "numelements=\"";
        size_t pa = a.find(needle);
        size_t pb = b.find(needle);

        if (pa == std::string_view::npos || pa != pb) return false;

        size_t qa = a.find('"', pa + needle.size());
        size_t qb = b.find('"', pb + needle.size());

        if (qa == std::string_view::npos || qb == std::string_view::npos) return false;
        if (a.substr(0, pa) != b.substr(0, pb) || a.substr(qa) != b.substr(qb)) return false;

        std::string_view va = a.substr(pa + needle.size(), qa - pa - needle.size());
        std::string_view vb = b.substr(pb + needle.size(), qb - pb - needle.size());
        return IsStrictSignedInt(va) && IsStrictSignedInt(vb);
    }

    std::string NormalizeNodeReferenceLine(std::string_view line)
    {
        std::string result;
        result.reserve(line.size());

        for (size_t i = 0; i < line.size();)
        {
            if (line[i] == '#' && i + 1 < line.size() && line[i + 1] >= '0' && line[i + 1] <= '9')
            {
                result.push_back('#');
                result.push_back('N');
                ++i;

                while (i < line.size() && line[i] >= '0' && line[i] <= '9') ++i;
                continue;
            }

            result.push_back(line[i++]);
        }

        return result;
    }

    bool IsNodeReferenceEquivalentLine(std::string_view a, std::string_view b)
    {
        if (a.find('#') == std::string_view::npos || b.find('#') == std::string_view::npos) return false;
        return NormalizeNodeReferenceLine(a) == NormalizeNodeReferenceLine(b);
    }

    bool IsRenamedParameterEquivalentLine(std::string_view a, std::string_view b)
    {
        // Classic mod snapshots can predate a Havok field rename, for example
        // "event" became "contactEvent". Same parameter shape and value under
        // a different name is the same line for a context line, since the base
        // content is what gets compiled for it anyway.
        constexpr std::string_view needle = "<hkparam name=\"";

        auto trim_left = [](std::string_view sv)
        {
            while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
            return sv;
        };

        a = trim_left(a);
        b = trim_left(b);

        if (!a.starts_with(needle) || !b.starts_with(needle)) return false;

        size_t qa = a.find('"', needle.size());
        size_t qb = b.find('"', needle.size());

        if (qa == std::string_view::npos || qb == std::string_view::npos) return false;

        return a.substr(qa + 1) == b.substr(qb + 1);
    }
}

bool nemesis::NLine::CanMatchUpdate(const nemesis::NLine& nline) const
{
    if (!nline.Value || !Value) return false;

    return !(*Value != *nline.Value) || IsMacroEquivalentLine(Value->ToString(), nline.Value->ToString())
           || IsFloatEquivalentLine(Value->ToString(), nline.Value->ToString())
           || IsNumelementEquivalentLine(Value->ToString(), nline.Value->ToString())
           || IsNodeReferenceEquivalentLine(Value->ToString(), nline.Value->ToString())
           || IsRenamedParameterEquivalentLine(Value->ToString(), nline.Value->ToString());
}

void nemesis::NLine::MatchAndUpdate(const std::string& mod_code, const nemesis::NLine& nline)
{
    if (!CanMatchUpdate(nline))
    {
        throw nemesis::NObjectException(
            "Mod update line to line to does not match (Mod: " + mod_code
            + ", Line: " + (!nline.Value ? "???" : std::to_string(nline.Value->GetLineNumber()))
            + ", File: "
            + (nline.Value ? nemesis::to_utf8_string(nline.Value->GetFilePath()) : std::string("???"))
            + ")");
    }

    if (nline.ModLines.empty()) return;

    for (auto& mod_line : nline.ModLines)
    {
        ModLines[mod_line.first] = mod_line.second->Clone();
    }
}

void nemesis::NLine::AddModLine(const std::string& modcode,
                                size_t linenum,
                                const std::filesystem::path& filepath,
                                nemesis::SemanticManager& manager)
{
    ModLines.emplace(modcode, std::make_unique<nemesis::ModLine>(modcode, linenum, filepath, manager));
}

void nemesis::NLine::AddModLine(const std::string& modcode,
                                size_t linenum,
                                const std::filesystem::path& filepath,
                                nemesis::SemanticManager& manager,
                                const nemesis::Line& line)
{
    ModLines.emplace(modcode, std::make_unique<nemesis::ModLine>(modcode, linenum, filepath, manager, line));
}
