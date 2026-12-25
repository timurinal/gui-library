#include "rendering/Effects.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <unordered_map>
#include <charconv>
#include <cctype>

namespace gui {
void source(cairo_t* cr, Color c) {
    cairo_set_source_rgba(cr, c.r / 255., c.g / 255., c.b / 255., c.a / 255.);
}
namespace {
std::string trim(std::string s) {
    auto first = s.find_first_not_of(" \t\n\r");
    if (first == s.npos)
        return {};
    return s.substr(first, s.find_last_not_of(" \t\n\r") - first + 1);
}
Color color(std::string s) {
    if (s == "transparent")
        return {0, 0, 0, 0};
    if (s.size() == 4 && s.front() == '#')
        s = std::string("#") + s[1] + s[1] + s[2] + s[2] + s[3] + s[3];
    unsigned n = 0;
    if ((s.size() != 7 && s.size() != 9) || s.front() != '#' ||
        std::from_chars(s.data() + 1, s.data() + s.size(), n, 16).ptr != s.data() + s.size())
        throw std::invalid_argument("Expected hex color: " + s);
    if (s.size() == 7)
        n = n * 256 + 255;
    return {Uint8(n >> 24), Uint8(n >> 16), Uint8(n >> 8), Uint8(n)};
}
float number(std::string s) {
    size_t pos = 0;
    float x = std::stof(s, &pos);
    if (!std::isfinite(x) || (pos < s.size() && s.substr(pos) != "px"))
        throw std::invalid_argument("Invalid length " + s);
    return std::clamp(x, -4096.f, 4096.f);
}
std::vector<std::string> commas(const std::string& s) {
    std::vector<std::string> parts;
    int depth = 0;
    size_t start = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '(')
            ++depth;
        else if (s[i] == ')')
            --depth;
        else if (s[i] == ',' && depth == 0) {
            parts.push_back(trim(s.substr(start, i - start)));
            start = i + 1;
        }
    }
    parts.push_back(trim(s.substr(start)));
    return parts;
}
float bezierAxis(float t, float a, float b) {
    float mt = 1 - t;
    return 3 * mt * mt * t * a + 3 * mt * t * t * b + t * t * t;
}
float bezierSlope(float t, float a, float b) {
    float mt = 1 - t;
    return 3 * mt * mt * a + 6 * mt * t * (b - a) + 3 * t * t * (1 - b);
}
float cubicBezier(float progress, float x1, float y1, float x2, float y2) {
    progress = std::clamp(progress, 0.f, 1.f);
    if (progress <= 0)
        return 0;
    if (progress >= 1)
        return 1;
    float t = progress;
    for (int i = 0; i < 8; ++i) {
        float x = bezierAxis(t, x1, x2) - progress;
        if (std::abs(x) < 1e-5f)
            break;
        float d = bezierSlope(t, x1, x2);
        if (std::abs(d) < 1e-6f)
            break;
        t = std::clamp(t - x / d, 0.f, 1.f);
    }
    return std::clamp(bezierAxis(t, y1, y2), 0.f, 1.f);
}
bool isTime(const std::string& s, float& ms) {
    try {
        if (s.size() > 2 && s.ends_with("ms")) {
            ms = std::stof(s.substr(0, s.size() - 2));
            return true;
        }
        if (s.size() > 1 && s.ends_with("s")) {
            ms = std::stof(s.substr(0, s.size() - 1)) * 1000.f;
            return true;
        }
    } catch (const std::exception&) {
    }
    return false;
}
bool parseEasing(const std::string& s, Easing& e) {
    if (s == "linear")
        e.kind = Easing::Linear;
    else if (s == "ease")
        e.kind = Easing::Ease;
    else if (s == "ease-in")
        e.kind = Easing::EaseIn;
    else if (s == "ease-out")
        e.kind = Easing::EaseOut;
    else if (s == "ease-in-out")
        e.kind = Easing::EaseInOut;
    else if (s.starts_with("cubic-bezier(") && s.ends_with(")")) {
        std::string inner = s.substr(13, s.size() - 14);
        std::vector<float> nums;
        for (auto& part : [&] {
                 std::vector<std::string> parts;
                 std::string cur;
                 for (char ch : inner) {
                     if (ch == ',') {
                         parts.push_back(trim(cur));
                         cur.clear();
                     } else
                         cur += ch;
                 }
                 parts.push_back(trim(cur));
                 return parts;
             }())
            nums.push_back(std::stof(part));
        if (nums.size() != 4)
            return false;
        e.kind = Easing::Bezier;
        e.x1 = nums[0];
        e.y1 = nums[1];
        e.x2 = nums[2];
        e.y2 = nums[3];
    } else
        return false;
    return true;
}
std::vector<std::string> words(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    int depth = 0;
    for (char ch : s) {
        if (ch == '(')
            ++depth;
        else if (ch == ')')
            --depth;
        if (std::isspace(static_cast<unsigned char>(ch)) && depth == 0) {
            if (!cur.empty()) {
                out.push_back(cur);
                cur.clear();
            }
        } else
            cur += ch;
    }
    if (!cur.empty())
        out.push_back(cur);
    return out;
}
bool sameColor(Color a, Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}
Color mixColor(Color a, Color b, float t) {
    // Interpolate premultiplied so fading from transparent does not sweep
    // through dark grey on the way to a light colour.
    t = std::clamp(t, 0.f, 1.f);
    float aa = a.a / 255.f, ba = b.a / 255.f;
    float alpha = aa + (ba - aa) * t;
    if (alpha <= 1e-4f)
        return {0, 0, 0, 0};
    auto mix = [&](Uint8 x, Uint8 y) {
        float px = x * aa, py = y * ba;
        float premul = px + (py - px) * t;
        return Uint8(std::clamp(std::lround(premul / alpha), 0l, 255l));
    };
    return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b),
            Uint8(std::clamp(std::lround(alpha * 255.f), 0l, 255l))};
}
float mixFloat(float a, float b, float t) { return a + (b - a) * t; }
} // namespace
float Easing::operator()(float t) const {
    switch (kind) {
    case Linear:
        return std::clamp(t, 0.f, 1.f);
    case Ease:
        return cubicBezier(t, .25f, .1f, .25f, 1.f);
    case EaseIn:
        return cubicBezier(t, .42f, 0.f, 1.f, 1.f);
    case EaseOut:
        return cubicBezier(t, 0.f, 0.f, .58f, 1.f);
    case EaseInOut:
        return cubicBezier(t, .42f, 0.f, .58f, 1.f);
    case Bezier:
        return cubicBezier(t, x1, y1, x2, y2);
    }
    return t;
}
bool lookDiffers(const Look& a, const Look& b, std::uint32_t prop) {
    switch (prop) {
    case MaskInk:
        return !sameColor(a.ink, b.ink);
    case MaskBg:
        return !sameColor(a.bg, b.bg) || a.gradient.has_value() != b.gradient.has_value() ||
               (a.gradient && !sameColor(*a.gradient, *b.gradient));
    case MaskBorder:
        return a.line != b.line || !sameColor(a.edge, b.edge);
    case MaskRadius:
        return a.radius != b.radius;
    case MaskShadow:
        return a.shadows != b.shadows;
    case MaskBlur:
        return a.blur != b.blur || a.saturation != b.saturation;
    case MaskGlass:
        return a.glass != b.glass;
    case MaskOpacity:
        return a.opacity != b.opacity;
    default:
        return false;
    }
}
void copyLookProp(Look& dst, const Look& src, std::uint32_t prop) {
    switch (prop) {
    case MaskInk:
        dst.ink = src.ink;
        break;
    case MaskBg:
        dst.bg = src.bg;
        dst.gradient = src.gradient;
        break;
    case MaskBorder:
        dst.line = src.line;
        dst.edge = src.edge;
        break;
    case MaskRadius:
        dst.radius = src.radius;
        break;
    case MaskShadow:
        dst.shadows = src.shadows;
        break;
    case MaskBlur:
        dst.blur = src.blur;
        dst.saturation = src.saturation;
        break;
    case MaskGlass:
        dst.glass = src.glass;
        break;
    case MaskOpacity:
        dst.opacity = src.opacity;
        break;
    default:
        break;
    }
}
Look mixLookProp(const Look& a, const Look& b, std::uint32_t prop, float t) {
    Look r = b;
    switch (prop) {
    case MaskInk:
        r.ink = mixColor(a.ink, b.ink, t);
        break;
    case MaskBg: {
        r.bg = mixColor(a.bg, b.bg, t);
        if (a.gradient || b.gradient) {
            Color ga = a.gradient.value_or(a.bg), gb = b.gradient.value_or(b.bg);
            r.gradient = mixColor(ga, gb, t);
        } else
            r.gradient.reset();
        break;
    }
    case MaskBorder:
        r.line = mixFloat(a.line, b.line, t);
        r.edge = mixColor(a.edge, b.edge, t);
        break;
    case MaskRadius:
        r.radius = mixFloat(a.radius, b.radius, t);
        break;
    case MaskShadow: {
        size_t n = std::max(a.shadows.size(), b.shadows.size());
        r.shadows.clear();
        r.shadows.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            Shadow sa, sb;
            if (i < a.shadows.size() && i < b.shadows.size()) {
                sa = a.shadows[i];
                sb = b.shadows[i];
            } else if (i < a.shadows.size()) {
                // A layer missing on the target fades out in place; Shadow{} would
                // default to opaque black and paint a dark flash during transitions.
                sa = a.shadows[i];
                sb = sa;
                sb.color = {sa.color.r, sa.color.g, sa.color.b, 0};
            } else {
                sb = b.shadows[i];
                sa = sb;
                sa.color = {sb.color.r, sb.color.g, sb.color.b, 0};
            }
            r.shadows.push_back({mixFloat(sa.dx, sb.dx, t), mixFloat(sa.dy, sb.dy, t),
                                 mixFloat(sa.softness, sb.softness, t),
                                 mixColor(sa.color, sb.color, t)});
        }
        break;
    }
    case MaskBlur:
        r.blur = mixFloat(a.blur, b.blur, t);
        r.saturation = mixFloat(a.saturation, b.saturation, t);
        break;
    case MaskGlass:
        r.glass = mixFloat(a.glass, b.glass, t);
        break;
    case MaskOpacity:
        r.opacity = mixFloat(a.opacity, b.opacity, t);
        break;
    default:
        break;
    }
    return r;
}
Keyframes parseKeyframes(std::string& sheet) {
    Keyframes sets;
    std::string out;
    out.reserve(sheet.size());
    size_t i = 0;
    while (i < sheet.size()) {
        auto at = sheet.find("@keyframes", i);
        if (at == sheet.npos) {
            out += sheet.substr(i);
            break;
        }
        out += sheet.substr(i, at - i);
        size_t p = at + 10;
        while (p < sheet.size() && std::isspace(static_cast<unsigned char>(sheet[p])))
            ++p;
        size_t nameStart = p;
        while (p < sheet.size() && (std::isalnum(static_cast<unsigned char>(sheet[p])) ||
                                    sheet[p] == '-' || sheet[p] == '_'))
            ++p;
        std::string name = sheet.substr(nameStart, p - nameStart);
        while (p < sheet.size() && sheet[p] != '{')
            ++p;
        if (p >= sheet.size() || name.empty()) {
            out += sheet.substr(at);
            break;
        }
        ++p;
        std::vector<KeyframeStop> stops;
        while (p < sheet.size()) {
            while (p < sheet.size() && std::isspace(static_cast<unsigned char>(sheet[p])))
                ++p;
            if (p < sheet.size() && sheet[p] == '}') {
                ++p;
                break;
            }
            size_t selStart = p;
            while (p < sheet.size() && sheet[p] != '{' && sheet[p] != '}')
                ++p;
            if (p >= sheet.size() || sheet[p] != '{')
                break;
            std::string sel = trim(sheet.substr(selStart, p - selStart));
            size_t declStart = p + 1;
            auto close = sheet.find('}', declStart);
            if (close == sheet.npos) {
                p = sheet.size();
                break;
            }
            std::string decls = sheet.substr(declStart, close - declStart);
            p = close + 1;
            Look look;
            look.apply(decls);
            for (auto& off : commas(sel)) {
                float offset = 0;
                if (off == "from")
                    offset = 0;
                else if (off == "to")
                    offset = 1;
                else if (off.ends_with("%")) {
                    try {
                        offset = std::stof(off.substr(0, off.size() - 1)) / 100.f;
                    } catch (const std::exception&) {
                        continue;
                    }
                } else
                    continue;
                stops.push_back({std::clamp(offset, 0.f, 1.f), look});
            }
        }
        std::stable_sort(stops.begin(), stops.end(),
                         [](const KeyframeStop& a, const KeyframeStop& b) {
                             return a.offset < b.offset;
                         });
        sets.sets[name] = std::move(stops);
        out += ' ';
        i = p;
    }
    sheet = std::move(out);
    return sets;
}
void Look::apply(std::string declarations) {
    std::istringstream rules(declarations);
    for (std::string rule; std::getline(rules, rule, ';');) {
        if (trim(rule).empty())
            continue;
        auto i = rule.find(':');
        auto key = trim(rule.substr(0, i)), v = trim(rule.substr(i + 1));
        std::istringstream parts(v);
        std::string a, b, c, d;
        parts >> a >> b >> c >> d;
        if (key == "color") {
            ink = color(v);
            setMask |= MaskInk;
        } else if (key == "background") {
            if (v.starts_with("linear-gradient(")) {
                auto comma = v.find(',');
                bg = color(trim(v.substr(16, comma - 16)));
                gradient = color(trim(v.substr(comma + 1, v.size() - comma - 2)));
            } else {
                bg = color(v);
                gradient.reset();
            }
            setMask |= MaskBg;
        } else if (key == "font-size") {
            font = std::max(1.f, number(v));
            setMask |= MaskFont;
        } else if (key == "font-weight") {
            weight = int(number(v));
            setMask |= MaskWeight;
        } else if (key == "font-family") {
            family = v;
            setMask |= MaskFamily;
        } else if (key == "text-align") {
            center = v == "center";
            setMask |= MaskCenter;
        } else if (key == "border-radius") {
            radius = std::max(0.f, number(v));
            setMask |= MaskRadius;
        } else if (key == "border") {
            line = std::max(0.f, number(a));
            edge = color(c);
            setMask |= MaskBorder;
        } else if (key == "box-shadow") {
            // A comma-separated list of outer shadows; later layers paint underneath.
            shadows.clear();
            for (auto& layer : commas(v)) {
                std::istringstream tok(layer);
                std::vector<std::string> t;
                for (std::string word; tok >> word;)
                    t.push_back(word);
                if (t.size() < 3)
                    throw std::invalid_argument("Invalid box-shadow: " + rule);
                Shadow shadow;
                size_t at = 0;
                shadow.dx = number(t[at++]);
                shadow.dy = number(t[at++]);
                shadow.softness = std::clamp(number(t[at++]), 0.f, 120.f);
                if (at < t.size() && t[at].starts_with("#"))
                    shadow.color = color(t[at]);
                else if (at + 1 < t.size())
                    shadow.color = color(t[at + 1]); // skip an optional spread
                shadows.push_back(shadow);
            }
            setMask |= MaskShadow;
        } else if (key == "backdrop-filter") {
            // blur(Npx) and saturate(X) in any order.
            auto blurAt = v.find("blur(");
            if (blurAt != v.npos) {
                auto close = v.find(')', blurAt);
                if (close == v.npos)
                    throw std::invalid_argument("Invalid backdrop-filter: " + rule);
                blur = std::clamp(number(v.substr(blurAt + 5, close - blurAt - 5)), 0.f, 120.f);
            }
            auto satAt = v.find("saturate(");
            if (satAt != v.npos) {
                auto close = v.find(')', satAt);
                if (close == v.npos)
                    throw std::invalid_argument("Invalid backdrop-filter: " + rule);
                saturation = std::clamp(std::stof(v.substr(satAt + 9, close - satAt - 9)), 0.f, 4.f);
            }
            setMask |= MaskBlur;
        } else if (key == "glass") {
            if (v == "liquid")
                glass = 1;
            else
                glass = std::clamp(std::stof(v), 0.f, 2.f);
            setMask |= MaskGlass;
        } else if (key == "opacity") {
            opacity = std::clamp(std::stof(v), 0.f, 1.f);
            setMask |= MaskOpacity;
        } else if (key == "transition") {
            transitions.clear();
            for (auto& part : commas(v)) {
                auto t = words(part);
                if (t.empty())
                    continue;
                TransitionSpec spec;
                spec.property = t[0];
                int times = 0;
                for (size_t j = 1; j < t.size(); ++j) {
                    float ms = 0;
                    if (isTime(t[j], ms)) {
                        if (times++ == 0)
                            spec.duration = ms;
                        else
                            spec.delay = ms;
                    } else
                        parseEasing(t[j], spec.easing);
                }
                transitions.push_back(std::move(spec));
            }
            setMask |= MaskTransitions;
        } else if (key == "animation") {
            animation = AnimationSpec{};
            if (v != "none") {
                AnimationSpec spec;
                spec.set = true;
                int times = 0;
                bool haveName = false;
                for (auto& word : words(v)) {
                    float ms = 0;
                    Easing easing;
                    if (isTime(word, ms)) {
                        if (times++ == 0)
                            spec.duration = ms;
                        else
                            spec.delay = ms;
                    } else if (word == "infinite")
                        spec.iterations = -1;
                    else if (word == "alternate" || word == "alternate-reverse")
                        spec.alternate = true;
                    else if (word == "forwards" || word == "both")
                        spec.forwards = true;
                    else if (word == "normal" || word == "reverse" || word == "none" ||
                             word == "backwards")
                        continue;
                    else if (parseEasing(word, easing))
                        spec.easing = easing;
                    else if (!haveName) {
                        spec.name = word;
                        haveName = true;
                    } else if (!word.empty() && std::isdigit(static_cast<unsigned char>(word[0])))
                        spec.iterations = std::max(1, std::stoi(word));
                }
                if (haveName)
                    animation = spec;
            }
            setMask |= MaskAnimation;
        } else
            throw std::invalid_argument("Unknown style: " + rule);
    }
}
void mergeLook(Look& dst, const Look& src) {
    if (src.setMask & MaskInk)
        dst.ink = src.ink;
    if (src.setMask & MaskBg) {
        dst.bg = src.bg;
        dst.gradient = src.gradient;
    }
    if (src.setMask & MaskBorder) {
        dst.line = src.line;
        dst.edge = src.edge;
    }
    if (src.setMask & MaskRadius)
        dst.radius = src.radius;
    if (src.setMask & MaskShadow)
        dst.shadows = src.shadows;
    if (src.setMask & MaskBlur) {
        dst.blur = src.blur;
        dst.saturation = src.saturation;
    }
    if (src.setMask & MaskGlass)
        dst.glass = src.glass;
    if (src.setMask & MaskOpacity)
        dst.opacity = src.opacity;
    if (src.setMask & MaskFont)
        dst.font = src.font;
    if (src.setMask & MaskWeight)
        dst.weight = src.weight;
    if (src.setMask & MaskFamily)
        dst.family = src.family;
    if (src.setMask & MaskCenter)
        dst.center = src.center;
    if (src.setMask & MaskTransitions)
        dst.transitions = src.transitions;
    if (src.setMask & MaskAnimation)
        dst.animation = src.animation;
    dst.setMask |= src.setMask;
}
std::shared_ptr<const StyleSheetData> compileStyleSheet(std::string sheet) {
    auto data = std::make_shared<StyleSheetData>();
    data->keyframes = parseKeyframes(sheet);
    for (size_t i = 0; i < sheet.size();) {
        auto start = sheet.find_first_not_of(" \n\t\r", i);
        if (start == sheet.npos)
            break;
        auto a = sheet.find('{', start), b = sheet.find('}', a);
        if (b == sheet.npos)
            throw std::invalid_argument("Invalid stylesheet");
        auto selector = trim(sheet.substr(start, sheet.find_last_not_of(" \n\t\r", a - 1) - start + 1));
        i = b + 1;
        if (selector.empty())
            continue;
        auto colon = selector.find(':');
        std::string base = selector.substr(0, colon);
        std::string state = colon == selector.npos ? "" : selector.substr(colon);
        Look look;
        look.apply(sheet.substr(a + 1, b - a - 1));
        StyleSheetData::StateRule rule;
        rule.look = look;
        if (state == ":hover")
            rule.hover = true;
        else if (state == ":active")
            rule.active = true;
        else if (state == ":focus")
            rule.focus = true;
        else if (!state.empty())
            continue;
        if (!base.empty() && base[0] == '.') {
            auto key = base.substr(1);
            if (state.empty())
                data->classRules[key].push_back(look);
            else
                data->classStates[key].push_back(rule);
        } else if (!base.empty() && base[0] == '#') {
            auto key = base.substr(1);
            if (state.empty())
                data->idRules[key].push_back(look);
            else
                data->idStates[key].push_back(rule);
        } else {
            if (state.empty())
                data->typeRules[base].push_back(look);
            else
                data->typeStates[base].push_back(rule);
        }
    }
    return data;
}
bool Look::hasShadow() const {
    for (const auto& s : shadows)
        if (s.color.a)
            return true;
    return false;
}
Look Look::withOpacity() const {
    if (opacity >= 1)
        return *this;
    Look faded = *this;
    auto fade = [&](Color& c) { c.a = Uint8(std::lround(c.a * opacity)); };
    fade(faded.ink);
    fade(faded.bg);
    fade(faded.edge);
    if (faded.gradient)
        fade(*faded.gradient);
    for (auto& s : faded.shadows)
        fade(s.color);
    faded.opacity = 1;
    return faded;
}
void Look::panel(cairo_t* cr, Rect r) const {
    auto* effects = Effects::get(cr);
    if (opacity >= 1)
        effects->panel(cr, r, *this);
    else
        effects->panel(cr, r, withOpacity());
    if (focus) {
        // The ring sits outside the widget, so focusing never shifts layout.
        Look ring;
        ring.line = 2;
        ring.edge = {83, 93, 218};
        ring.radius = radius + 3;
        ring.opacity = opacity;
        effects->panel(cr, {r.x - 3, r.y - 3, r.width + 6, r.height + 6}, ring);
    }
}
Vec2 Look::label(cairo_t* cr, const std::string& s, Rect r) const {
    // Cache shaped Pango layouts across frames: text, metrics and wrapping are
    // expensive to rebuild every frame, and measuring calls repeat too.
    struct CachedLayout {
        PangoLayout* layout = nullptr;
        Vec2 size{};
        std::uint64_t used = 0;
        ~CachedLayout() {
            if (layout)
                g_object_unref(layout);
        }
        CachedLayout() = default;
        CachedLayout(const CachedLayout&) = delete;
        CachedLayout& operator=(const CachedLayout&) = delete;
        CachedLayout(CachedLayout&& o) noexcept : layout(o.layout), size(o.size), used(o.used) {
            o.layout = nullptr;
        }
        CachedLayout& operator=(CachedLayout&& o) noexcept {
            if (this != &o) {
                if (layout)
                    g_object_unref(layout);
                layout = o.layout;
                size = o.size;
                used = o.used;
                o.layout = nullptr;
            }
            return *this;
        }
    };
    struct LayoutCache {
        std::unordered_map<std::string, CachedLayout> entries;
        std::uint64_t clock = 0;
    };
    thread_local LayoutCache cache;
    const bool draw = r.width > 0 && r.height > 0;
    const int widthUnits = r.width > 0 ? int(r.width * PANGO_SCALE) : 0;
    std::string key;
    key.reserve(s.size() + family.size() + 48);
    key += family;
    key.push_back('\x1f');
    key += std::to_string(weight);
    key.push_back('\x1f');
    key += std::to_string(int(std::lround(font * 1000)));
    key.push_back('\x1f');
    key += wrap ? 'w' : 'e';
    key += center ? 'c' : 'l';
    key.push_back('\x1f');
    key += std::to_string(widthUnits);
    key.push_back('\x1f');
    key += s;
    std::uint64_t tick = ++cache.clock;
    auto it = cache.entries.find(key);
    CachedLayout* entry = nullptr;
    if (it == cache.entries.end()) {
        if (cache.entries.size() > 2048) {
            // Drop the least recently used half once the cache gets large.
            std::vector<std::uint64_t> used;
            used.reserve(cache.entries.size());
            for (const auto& kv : cache.entries)
                used.push_back(kv.second.used);
            std::nth_element(used.begin(), used.begin() + used.size() / 2, used.end());
            std::uint64_t cutoff = used[used.size() / 2];
            std::erase_if(cache.entries, [&](const auto& kv) { return kv.second.used <= cutoff; });
        }
        CachedLayout fresh;
        auto* layout = pango_cairo_create_layout(cr);
        auto* desc = pango_font_description_new();
        pango_font_description_set_family(desc, family.c_str());
        pango_font_description_set_absolute_size(desc, font * PANGO_SCALE);
        pango_font_description_set_weight(desc, PangoWeight(weight));
        pango_layout_set_font_description(layout, desc);
        pango_font_description_free(desc);
        pango_layout_set_text(layout, s.c_str(), -1);
        if (r.width > 0) {
            pango_layout_set_width(layout, widthUnits);
            if (wrap)
                pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
            else
                pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
            if (center)
                pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
        }
        int w, h;
        pango_layout_get_pixel_size(layout, &w, &h);
        fresh.layout = layout;
        fresh.size = {float(w), float(h)};
        fresh.used = tick;
        entry = &cache.entries.emplace(std::move(key), std::move(fresh)).first->second;
    } else {
        entry = &it->second;
        entry->used = tick;
    }
    if (draw) {
        pango_cairo_update_layout(cr, entry->layout);
        Effects::get(cr)->ink.push_back(r);
        cairo_save(cr);
        cairo_rectangle(cr, r.x, r.y, r.width, r.height);
        cairo_clip(cr);
        source(cr, ink);
        cairo_move_to(cr, r.x, r.y + (r.height - entry->size.y) / 2);
        pango_cairo_show_layout(cr, entry->layout);
        cairo_restore(cr);
    }
    return entry->size;
}
} // namespace gui
