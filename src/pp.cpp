#include "pp.hpp"

#include "events.hpp"
#include "main.hpp"
#include "songs.hpp"
#include "types.hpp"
#include "custom-types/delegate.hpp"
#include "metacore/maps.hpp"
#include "metacore/unity.hpp"
#include "rfl/json.hpp"
#include "song-details/SongDetails.hpp"
#include "web-utils/WebUtils.hpp"

#include "GlobalNamespace/BeatmapCharacteristicExtensions.hpp"
#include "GlobalNamespace/BeatmapDifficulty.hpp"
#include "GlobalNamespace/BeatmapDifficultySerializedMethods.hpp"
#include "System/Action_1.hpp"

using namespace GlobalNamespace;
using namespace MetaCore;

using MapInfo = std::tuple<std::optional<PP::BLSongDiff>, std::optional<PP::SSSongDiff>, std::optional<PP::SSV3SongDiff>>;
static CacheMap<std::string, MapInfo, 32> songCache;

struct Request {
    template <typename R, typename... Ts>
    struct tuple_fn {
        using value = std::function<R()>;
    };
    template <typename R, typename... Ts>
    struct tuple_fn<R, std::tuple<Ts...>> {
        using value = std::function<R(Ts...)>;
    };
    using callback = tuple_fn<void, MapInfo>::value;

    std::string const key;

    std::optional<PP::BLSongDiff> blSong = std::nullopt;
    bool hasBl = false;
    std::optional<PP::SSSongDiff> ssSong = std::nullopt;
    bool hasSs = false;
    std::optional<PP::SSV3SongDiff> ssV3Song = std::nullopt;
    bool hasSsV3 = false;

    std::vector<callback> callbacks{};

    bool CheckDone() {
        if (!hasBl || !hasSs || !hasSsV3)
            return false;
        for (auto& callback : callbacks)
            callback(blSong, ssSong, ssV3Song);
        songCache.push(key, {std::move(blSong), std::move(ssSong), std::move(ssV3Song)});
        return true;
    }

    bool AddBl(std::optional<PP::BLSongDiff> song) {
        blSong = song;
        hasBl = true;
        return CheckDone();
    }

    bool AddSs(std::optional<PP::SSSongDiff> song) {
        ssSong = song;
        hasSs = true;
        return CheckDone();
    }

    bool AddSsV3(std::optional<PP::SSV3SongDiff> song) {
        ssV3Song = std::move(song);
        hasSsV3 = true;
        return CheckDone();
    }

    Request() = default;
    Request(std::string key) : key(std::move(key)) {}
};

static std::map<std::string, Request> requests;

static constexpr double ScoresaberMult = 42.117208413;

std::vector<std::pair<double, double>> const PP::BeatLeaderCurve = {
    {1.0, 7.2},      {0.999, 6.241}, {0.9975, 5.158}, {0.995, 4.010}, {0.9925, 3.241}, {0.99, 2.700}, {0.9875, 2.303}, {0.985, 2.007},
    {0.9825, 1.786}, {0.98, 1.618},  {0.9775, 1.490}, {0.975, 1.392}, {0.9725, 1.315}, {0.97, 1.256}, {0.965, 1.167},  {0.96, 1.094},
    {0.955, 1.039},  {0.95, 1.000},  {0.94, 0.926},   {0.93, 0.861},  {0.92, 0.804},   {0.91, 0.760}, {0.9, 0.727},    {0.875, 0.675},
    {0.85, 0.627},   {0.825, 0.584}, {0.8, 0.549},    {0.75, 0.469},  {0.7, 0.400},    {0.65, 0.343}, {0.6, 0.297},    {0.0, 0.000},
};

std::vector<std::pair<double, double>> const PP::ScoreSaberCurve = {
    {1.0, 5.367394282890631},
    {0.9995, 5.019543595874787},
    {0.999, 4.715470646416203},
    {0.99825, 4.325027383589547},
    {0.9975, 3.996793606763322},
    {0.99625, 3.5526145337555373},
    {0.995, 3.2022017597337955},
    {0.99375, 2.9190155639254955},
    {0.9925, 2.685667856592722},
    {0.99125, 2.4902905794106913},
    {0.99, 2.324506282149922},
    {0.9875, 2.058947159052738},
    {0.985, 1.8563887693647105},
    {0.9825, 1.697536248647543},
    {0.98, 1.5702410055532239},
    {0.9775, 1.4664726399289512},
    {0.975, 1.3807102743105126},
    {0.9725, 1.3090333065057616},
    {0.97, 1.2485807759957321},
    {0.965, 1.1552120359501035},
    {0.96, 1.0871883573850478},
    {0.955, 1.0388633331418984},
    {0.95, 1.0},
    {0.94, 0.9417362980580238},
    {0.93, 0.9039994071865736},
    {0.92, 0.8728710341448851},
    {0.91, 0.8488375988124467},
    {0.9, 0.825756123560842},
    {0.875, 0.7816934560296046},
    {0.85, 0.7462290664143185},
    {0.825, 0.7150465663454271},
    {0.8, 0.6872268862950283},
    {0.75, 0.6451808210101443},
    {0.7, 0.6125565959114954},
    {0.65, 0.5866010012767576},
    {0.6, 0.18223233667439062},
    {0.0, 0.},
};

std::vector<std::string> PP::GetModStringsBL(GameplayModifiers* modifiers, bool speeds, bool failed, BLCustomModifiers customModifiers) {
    std::vector<std::string> ret;
    if (modifiers->_disappearingArrows)
        ret.emplace_back("da");
    // override normal speed modifiers with custom ones, but they use the same strings, only the ratings change
    bool const customSpeed = customModifiers.betterFasterSong || customModifiers.betterSuperFastSong;
    if (!customSpeed && speeds && modifiers->_songSpeed == GameplayModifiers::SongSpeed::Faster)
        ret.emplace_back("fs");
    if (!customSpeed && speeds && modifiers->_songSpeed == GameplayModifiers::SongSpeed::Slower)
        ret.emplace_back("ss");
    if (!customSpeed && speeds && modifiers->_songSpeed == GameplayModifiers::SongSpeed::SuperFast)
        ret.emplace_back("sf");
    if (speeds && customModifiers.betterFasterSong)
        ret.emplace_back("fs");
    if (speeds && customModifiers.betterSuperFastSong)
        ret.emplace_back("sf");
    if (customModifiers.outsidePlatform)
        ret.emplace_back("op");
    if (modifiers->_ghostNotes)
        ret.emplace_back("gn");
    if (modifiers->_noArrows)
        ret.emplace_back("na");
    if (modifiers->_noBombs)
        ret.emplace_back("nb");
    if (failed && modifiers->_noFailOn0Energy)
        ret.emplace_back("nf");
    if (modifiers->_enabledObstacleType == GameplayModifiers::EnabledObstacleType::NoObstacles)
        ret.emplace_back("no");
    if (modifiers->_proMode)
        ret.emplace_back("pm");
    if (modifiers->_smallCubes)
        ret.emplace_back("sc");
    if (modifiers->_instaFail)
        ret.emplace_back("if");
    if (modifiers->_energyType == GameplayModifiers::EnergyType::Battery)
        ret.emplace_back("be");
    if (modifiers->_strictAngles)
        ret.emplace_back("sa");
    if (modifiers->_zenMode)
        ret.emplace_back("zm");
    return ret;
}

static double Interpolate(double x, std::vector<std::pair<double, double>> const& curve) {
    int i = 1;
    for (; i + 1 < curve.size(); i++) {
        if (curve[i].first <= x)
            break;
    }

    double const middle_dis = (x - curve[i - 1].first) / (curve[i].first - curve[i - 1].first);
    return curve[i - 1].second + middle_dis * (curve[i].second - curve[i - 1].second);
}

float PP::AccCurve(float acc, std::vector<std::pair<double, double>> const& curve) {
    return Interpolate(acc, curve);
}

// https://github.com/BeatLeader/beatleader-website/blob/12415e959374f1813120fd67b9889ee3054e715e/src/utils/beatleader/rebalanced-pp.js
namespace BLCalc {
    using Curve = std::vector<std::pair<double, double>>;

    // the parameters of the generated curve shape for a given predicted accuracy
    struct Shape {
        double predictedAcc;
        double a;
        double c;
        double k;
        double w;
        double k2;
        double p2;
    };

    static constexpr Shape StandardShape = {0, 1, 1, 4.86, 0.6, 2.88, 2.46};

    static constexpr std::array<Shape, 9> Shapes = {{
        {0.955, 1.0, -5.3, 4.86, 0.6, 2.88, 2.46},
        {0.96, 0.99, -3.0, 4.3, 0.66, 4.8, 1.85},
        {0.965, 0.988, -2.4, 4.5, 0.64, 4.5, 1.95},
        {0.97, 0.986, -2.2, 4.7, 0.62, 4.2, 2.05},
        {0.975, 0.983, 0, 4.86, 0.6, 3.8, 2.15},
        {0.98, 0.983, 0, 4.86, 0.6, 3.35, 2.3},
        {0.985, 0.985, -0.6, 4.86, 0.6, 2.88, 2.46},
        {0.99, 0.99, 0, 4.86, 0.6, 2.88, 2.46},
        {0.995, 0.99, 0, 4.86, 0.6, 2.88, 2.46},
    }};

    static Shape GetShape(double predictedAcc) {
        if (predictedAcc >= Shapes.back().predictedAcc)
            return Shapes.back();
        int i = 1;
        while (Shapes[i].predictedAcc < predictedAcc)
            i++;
        auto const& low = Shapes[i - 1];
        auto const& high = Shapes[i];
        double const t = (predictedAcc - low.predictedAcc) / (high.predictedAcc - low.predictedAcc);
        return {
            predictedAcc,
            std::lerp(low.a, high.a, t),
            std::lerp(low.c, high.c, t),
            std::lerp(low.k, high.k, t),
            std::lerp(low.w, high.w, t),
            std::lerp(low.k2, high.k2, t),
            std::lerp(low.p2, high.p2, t),
        };
    }

    static double ShapeValue(Shape const& shape, double x) {
        static constexpr double Y0 = 0.256;
        auto const [_, a, c, k, w, k2, p2] = shape;

        if (x <= 0.6)
            return Y0 / 0.6 * x;
        if (x <= 0.95) {
            double const u = (x - 0.6) / 0.35;
            return Y0 + (1 - Y0) * ((1 - w) * u + w * std::expm1(k * u) / std::expm1(k));
        }

        // slope at 0.95
        double const m = (1 - Y0) / 0.35 * (1 - w + w * k * std::exp(k) / std::expm1(k));
        double const height = 6.424 - 0.05 * m;
        auto const top = [&](double x) {
            return 1 + m * (x - 0.95) + height * std::expm1(k2 * std::pow((x - 0.95) / 0.05, p2)) / std::expm1(k2);
        };
        if (x <= a)
            return top(x);

        // above a, continue with the slope at a, easing into that slope multiplied by (1 - c)
        double const u = (a - 0.95) / 0.05;
        double const slope = m + height * std::exp(k2 * std::pow(u, p2)) / std::expm1(k2) * (k2 * p2 / 0.05) * std::pow(u, p2 - 1);
        double const endSlope = slope * (1 - c);
        return top(a) + endSlope * (x - a) + (slope - endSlope) * (1 - a) * -std::expm1(-(x - a) / (1 - a));
    }

    // monotone cubic interpolation of the base curve
    static double SmoothBase(double x) {
        static auto const points = Curve(PP::BeatLeaderCurve.rbegin(), PP::BeatLeaderCurve.rend());
        static auto const slopes = []() {
            auto const width = [](int i) {
                return points[i + 1].first - points[i].first;
            };
            auto const slope = [&](int i) {
                return (points[i + 1].second - points[i].second) / width(i);
            };
            int const last = points.size() - 1;
            std::vector<double> ret(points.size());
            ret[0] = slope(0);
            ret[last] = slope(last - 1);
            for (int i = 1; i < last; i++) {
                double const w1 = 2 * width(i) + width(i - 1);
                double const w2 = width(i) + 2 * width(i - 1);
                ret[i] = (w1 + w2) / (w1 / slope(i - 1) + w2 / slope(i));
            }
            return ret;
        }();

        if (x <= points.front().first)
            return points.front().second;
        if (x >= points.back().first)
            return points.back().second;
        int i = 0;
        while (points[i + 1].first < x)
            i++;
        double const h = points[i + 1].first - points[i].first;
        double const t = (x - points[i].first) / h;
        double const t2 = t * t;
        double const t3 = t2 * t;
        return (2 * t3 - 3 * t2 + 1) * points[i].second + (t3 - 2 * t2 + t) * h * slopes[i] + (3 * t2 - 2 * t3) * points[i + 1].second +
               (t3 - t2) * h * slopes[i + 1];
    }

    static double ShapedValue(Shape const& shape, double x) {
        auto const factorAt = [](double x) {
            double const reference = ShapeValue(StandardShape, x);
            return reference > 0 ? SmoothBase(x) / reference : 0;
        };

        double factor;
        if (shape.a < 0.9995 && x > shape.a) {
            static constexpr double Step = 1e-5;
            double const atA = factorAt(shape.a);
            factor = atA + (atA - factorAt(shape.a - Step)) / Step * (x - shape.a);
        } else
            factor = factorAt(x);

        double const base = SmoothBase(x);
        return factor > 0 ? std::min(base, ShapeValue(shape, x) * factor) : base;
    }

    // logarithmic nerf that reaches the minimum multiplier at end
    static double ShortMapMultiplier(double value, double start, double end, double minimum) {
        if (value <= 0 || value >= start)
            return 1;
        return std::max(1 - (1 - minimum) * std::log(start / value) / std::log(start / end), minimum);
    }

    static Curve BuildCurve(double predictedAcc, double sliderPercentage, int notes, double noteSpan) {
        bool const adjusted = predictedAcc > 0.6 && predictedAcc < 0.9995;
        // maps with a predicted accuracy at or below the first shape just use the base curve
        bool const shaped = adjusted && predictedAcc > Shapes.front().predictedAcc;
        double const sliderTilt = adjusted ? 0.2 * sliderPercentage : 0;
        double const multiplier = ShortMapMultiplier(notes, 115, 20, 0.8031) * ShortMapMultiplier(noteSpan, 75, 12, 0.9);

        Curve ret;
        if (!shaped && sliderTilt == 0) {
            ret = PP::BeatLeaderCurve;
            for (auto& point : ret)
                point.second *= multiplier;
            return ret;
        }

        auto const shape = shaped ? GetShape(predictedAcc) : StandardShape;

        auto const round = [](double x) {
            return std::round(x * 1e6) / 1e6;
        };
        std::set<double, std::greater<double>> accuracies;
        for (auto const& point : PP::BeatLeaderCurve)
            accuracies.emplace(round(point.first));
        for (int i = 0; i <= 70; i++)
            accuracies.emplace(round(0.6 + i * 0.005));
        for (int i = 0; i <= 100; i++)
            accuracies.emplace(round(0.95 + i * 0.0005));
        accuracies.emplace(round(shape.a));

        ret.reserve(accuracies.size());
        for (double const x : accuracies) {
            double value = shaped ? ShapedValue(shape, x) : Interpolate(x, PP::BeatLeaderCurve);
            value *= std::exp(sliderTilt * std::clamp(x - predictedAcc, -0.015, 0.015) * 100);
            ret.emplace_back(x, value * multiplier);
        }
        return ret;
    }

    static Curve const& GetCurve(double predictedAcc, double sliderPercentage, int notes, double noteSpan) {
        static thread_local CacheMap<std::tuple<double, double, int, double>, Curve, 8> cache;
        std::tuple const key = {predictedAcc, sliderPercentage, notes, noteSpan};
        if (!cache.contains(key))
            cache.push(key, BuildCurve(predictedAcc, sliderPercentage, notes, noteSpan));
        return cache[key];
    }

    static double Smoothstep(double x) {
        x = std::clamp(x, 0.0, 1.0);
        return x * x * (3 - 2 * x);
    }

    static double InverseLerp(double start, double end, double x) {
        return std::clamp((x - start) / (end - start), 0.0, 1.0);
    }

    static double PassPP(double accuracy, double passRating, double predictedAcc) {
        if (passRating > 13)
            passRating = 13 + (passRating - 13) * 0.5;
        double const pp = passRating > 0 ? 12.3 * std::exp(0.85966 * std::pow(passRating, 1 / 2.62)) - 30 : 0;
        if (pp <= 0)
            return 0;
        if (predictedAcc <= 0)
            return pp;
        return pp * std::clamp(std::exp(6 * (accuracy - (2 * predictedAcc - 1))), 0.8, 3.0);
    }

    static double AccPP(double curveValue, double accRating) {
        return accRating > 0 ? curveValue * accRating * 34.519 : 0;
    }

    static double TechPP(double techRating) {
        static constexpr double Knee = 6.2754;
        if (techRating > Knee)
            techRating = Knee + (techRating - Knee) * 0.7;
        return techRating > 0 ? techRating * 5.7887 : 0;
    }

    // exponent applied to the curve, relative to its value at 96%
    static double CurvePower(double stars) {
        if (stars < 5.3718)
            return std::lerp(1.08, 1.0, InverseLerp(3.478, 5.3718, stars));
        return std::lerp(1.0, 0.9, InverseLerp(7.1529, 9.6894, stars));
    }

    static constexpr double LowStarBonusEnd = 8.8584;

    static double LowStarMultiplier(double stars) {
        if (stars >= LowStarBonusEnd)
            return 1;
        return 1 + 0.007593 * std::pow(LowStarBonusEnd - std::max(stars, 0.0), 1.98);
    }

    // bonus to acc pp for mid star maps when close to or above the predicted accuracy
    static double MidStarMultiplier(double accuracy, double stars, double predictedAcc) {
        if (predictedAcc <= 0)
            return 1;
        double const starBonus = Smoothstep(InverseLerp(4.2508, 6.3762, stars)) * Smoothstep(InverseLerp(10.5, 8, stars));
        return 1 + 0.05 * starBonus * Smoothstep((accuracy - (predictedAcc - 0.03)) / 0.03);
    }

    // the star rating without rounding or modifier multipliers, since the one from the api doesn't account for speed modifiers
    static double CalculateStars(double curveAt96, double accRating, double passRating, double techRating, double predictedAcc) {
        double const base = (PassPP(0.96, passRating, predictedAcc) + AccPP(curveAt96, accRating) + TechPP(techRating)) / 52;
        if (base <= 0 || base >= LowStarBonusEnd)
            return base;

        // the low star bonus depends on the star rating including the bonus
        double low = base;
        double high = LowStarBonusEnd;
        while (high - low > 1e-6) {
            double const mid = (low + high) / 2;
            if (mid < base * LowStarMultiplier(mid))
                low = mid;
            else
                high = mid;
        }
        return (low + high) / 2;
    }
}

bool PP::IsRanked(PP::BLSongDiff const& map) {
    // https://github.com/BeatLeader/beatleader-qmod/blob/b5b7dc811f6b39f52451d2dad9ebb70f3ad4ad57/src/UI/LevelInfoUI.cpp#L78
    return map.stars > 0 && map.rankedStatus.get() == 3;
}

bool PP::IsRanked(PP::SSSongDiff const& map) {
    return map > 0;
}

bool PP::IsRanked(PP::SSV3SongDiff const& map) {
    return map.maxPP > 0 && map.curve.size() > 1;
}

float PP::Calculate(PP::BLSongDiff const& map, float percentage, GameplayModifiers* modifiers, bool failed, BLCustomModifiers customModifiers) {
    if (failed || percentage <= 0)
        return 0;
    double const accuracy = std::min(percentage, 1.0f);

    double passRating = map.passRating;
    double accRating = map.accRating;
    double techRating = map.techRating;
    double predictedAcc = map.predictedAcc;
    double sliderPercentage = map.sliderPercentage.value_or(0);
    double noteSpan = map.noteSpan.value_or(0);

    auto const setRatings = [&](float pass, float acc, float tech, float predicted, float sliders, double timeScale) {
        passRating = pass;
        accRating = acc;
        techRating = tech;
        predictedAcc = predicted;
        sliderPercentage = sliders;
        noteSpan /= timeScale;
    };

    bool const precalculatedSpeeds = map.modifiersRating.has_value();
    if (precalculatedSpeeds) {
        auto const& ratings = *map.modifiersRating;
        // the custom speeds don't have their own slider percentages
        if (customModifiers.betterSuperFastSong)
            setRatings(ratings.bsfPassRating, ratings.bsfAccRating, ratings.bsfTechRating, ratings.bsfPredictedAcc, sliderPercentage, 1.5);
        else if (customModifiers.betterFasterSong)
            setRatings(ratings.bfsPassRating, ratings.bfsAccRating, ratings.bfsTechRating, ratings.bfsPredictedAcc, sliderPercentage, 1.2);
        else if (modifiers->_songSpeed == GameplayModifiers::SongSpeed::SuperFast)
            setRatings(ratings.sfPassRating, ratings.sfAccRating, ratings.sfTechRating, ratings.sfPredictedAcc, ratings.sfSliderPercentage, 1.5);
        else if (modifiers->_songSpeed == GameplayModifiers::SongSpeed::Faster)
            setRatings(ratings.fsPassRating, ratings.fsAccRating, ratings.fsTechRating, ratings.fsPredictedAcc, ratings.fsSliderPercentage, 1.2);
        else if (modifiers->_songSpeed == GameplayModifiers::SongSpeed::Slower)
            setRatings(ratings.ssPassRating, ratings.ssAccRating, ratings.ssTechRating, ratings.ssPredictedAcc, ratings.ssSliderPercentage, 0.85);
    }

    double multiplier = 1;
    auto const mods = GetModStringsBL(modifiers, !precalculatedSpeeds, failed, customModifiers);
    for (auto& mod : mods) {
        auto value = map.modifierValues.find(mod);
        if (value != map.modifierValues.end())
            multiplier += value->second;
    }

    auto const& curve = BLCalc::GetCurve(predictedAcc, sliderPercentage, map.notes, noteSpan);
    double const curveAt96 = Interpolate(0.96, curve);
    // modifier multipliers don't affect the stars
    double const stars = BLCalc::CalculateStars(curveAt96, accRating, passRating, techRating, predictedAcc);

    passRating *= multiplier;
    accRating *= multiplier;
    techRating *= multiplier;

    logger.debug("calculating pp with ratings {} {} {}, stars {}", passRating, accRating, techRating, stars);

    double const curveValue = curveAt96 * std::pow(Interpolate(accuracy, curve) / curveAt96, BLCalc::CurvePower(stars));

    double const passPP = BLCalc::PassPP(accuracy, passRating, predictedAcc);
    double const accPP = BLCalc::AccPP(curveValue, accRating) * BLCalc::MidStarMultiplier(accuracy, stars, predictedAcc);
    double const techPP = BLCalc::TechPP(techRating);
    return (passPP + accPP + techPP) * 1.0128 * BLCalc::LowStarMultiplier(stars);
}

float PP::Calculate(PP::SSSongDiff const& map, float percentage, GameplayModifiers* modifiers, bool failed) {
    if (failed)
        percentage /= 2;
    float const multiplier = AccCurve(percentage, ScoreSaberCurve);
    return multiplier * map * ScoresaberMult;
}

float PP::Calculate(PP::SSV3SongDiff const& map, float percentage, GameplayModifiers* modifiers, bool failed) {
    if (failed || percentage <= 0 || !IsRanked(map))
        return 0;
    // negative modifiers give no pp at all, and positive ones have no effect
    if (modifiers->_noArrows || modifiers->_noBombs || modifiers->_songSpeed == GameplayModifiers::SongSpeed::Slower ||
        modifiers->_enabledObstacleType == GameplayModifiers::EnabledObstacleType::NoObstacles)
        return 0;
    return AccCurve(std::min(percentage, 1.0f), map.curve) * map.maxPP;
}

static void ProcessResponseBL(PP::BLSong song, BeatmapKey map) {
    logger.debug("processing bl respose");
    std::string const characteristic = BeatmapCharacteristicExtensions::SerializedName(map.characteristic);
    std::string const difficulty = BeatmapDifficultySerializedMethods::SerializedName(map.difficulty);
    std::string const name = map.SerializedName();

    for (auto const& diff : song.difficulties) {
        if (diff.characteristic.get() == characteristic && diff.difficulty.get() == difficulty) {
            logger.debug("found correct difficulty, {:.2f} stars", diff.stars);
            if (requests[name].AddBl(std::move(diff)))
                requests.erase(name);
            return;
        }
    }
    logger.debug("failed to find characteristic {} and difficulty {} in response", characteristic, difficulty);
    logger.debug("{}", rfl::json::write(song));
    if (requests[name].AddBl(std::nullopt))
        requests.erase(name);
}

struct BLResponse {
    std::vector<rfl::Generic> difficulties;
};

static rfl::Result<PP::BLSong> ParseResponseBL(std::string const& json) {
    return rfl::json::read<BLResponse>(json).transform([](auto response) {
        PP::BLSong song;
        // difficulties without ratings have null values, which shouldn't prevent the others from being parsed
        for (auto const& generic : response.difficulties) {
            if (auto diff = rfl::from_generic<PP::BLSongDiff>(generic))
                song.difficulties.emplace_back(std::move(*diff));
            else
                logger.debug("skipping bl difficulty: {}", diff.error().what());
        }
        return song;
    });
}

static void GetMapInfoBL(BeatmapKey map, std::string hash) {
    static auto const setNone = [](BeatmapKey map) {
        Engine::ScheduleMainThread([name = std::string(map.SerializedName())]() {
            if (requests[name].AddBl(std::nullopt))
                requests.erase(name);
        });
    };

    std::string const url = "https://api.beatleader.com/map/hash/" + hash;

    WebUtils::GetAsync<WebUtils::StringResponse>({url, std::string(MOD_ID " " VERSION)}, [map](WebUtils::StringResponse response) {
        if (!response.IsSuccessful() || !response.responseData) {
            logger.error("bl pp request failed {} {}", response.httpCode, response.curlStatus);
            setNone(map);
            return;
        }
        logger.debug("got bl respose");
        auto song = ParseResponseBL(*response.responseData);
        if (!song) {
            logger.error("failed to parse beatleader response: {}", song.error().what());
            logger.debug("{}", *response.responseData);
            setNone(map);
        } else
            Engine::ScheduleMainThread([song = std::move(song.value()), map]() { ProcessResponseBL(std::move(song), map); });
    });
}

static SongDetailsCache::SongDetails* songDetailsInstance = nullptr;

static void GetSongDetails(auto&& callback) {
    if (songDetailsInstance) {
        callback(songDetailsInstance);
        return;
    }

    logger.debug("initializing song details");

    std::thread([callback]() mutable {
        songDetailsInstance = SongDetailsCache::SongDetails::Init().get();
        callback(songDetailsInstance);
    }).detach();
}

static void GetMapInfoSS(BeatmapKey map, std::string hash) {
    std::string const characteristic = BeatmapCharacteristicExtensions::SerializedName(map.characteristic);
    int const difficulty = (int) map.difficulty;
    std::string const name = map.SerializedName();

    GetSongDetails([name, hash, characteristic, difficulty](auto details) {
        auto const setNone = [&name]() {
            Engine::ScheduleMainThread([name]() {
                if (requests[name].AddSs(std::nullopt))
                    requests.erase(name);
            });
        };

        logger.debug("got song details");
        auto const& song = details->songs.FindByHash(hash);
        if (song == SongDetailsCache::Song::none) {
            setNone();
            return;
        }
        logger.debug("processing song details");
        auto const& diff = song.GetDifficulty((SongDetailsCache::MapDifficulty) difficulty, characteristic);
        if (diff == SongDetailsCache::SongDifficulty::none) {
            setNone();
            return;
        }
        logger.debug("found correct difficulty, {:.2f} stars", diff.starsSS);

        Engine::ScheduleMainThread([name, stars = diff.starsSS]() {
            if (requests[name].AddSs(stars))
                requests.erase(name);
        });
    });
}

struct SSV3Realm {
    int realmId;
    std::string leaderboardStatus;
    std::optional<float> stars;
};

struct SSV3Leaderboard {
    int id;
    SSV3Realm realm;
};

struct SSV3Curve {
    std::optional<float> maxPP;
    std::vector<std::pair<double, double>> curve;
};

template <class T>
static std::optional<T> SyncGetScoreSaber(std::string const& path) {
    auto const response = WebUtils::Get<WebUtils::StringResponse>({"https://scoresaber.com/api/v2/" + path, std::string(MOD_ID " " VERSION)});
    // maps without a leaderboard are expected
    if (response.httpCode == 404)
        return std::nullopt;
    if (!response.IsSuccessful() || !response.responseData) {
        logger.error("ss pp request for {} failed {} {}", path, response.httpCode, response.curlStatus);
        return std::nullopt;
    }
    auto ret = rfl::json::read<T>(*response.responseData);
    if (!ret) {
        logger.error("failed to parse scoresaber response: {}", ret.error().what());
        logger.debug("{}", *response.responseData);
        return std::nullopt;
    }
    return std::move(ret.value());
}

static std::optional<PP::SSV3SongDiff> RequestSSV3(std::string const& leaderboardPath) {
    auto const leaderboard = SyncGetScoreSaber<SSV3Leaderboard>(leaderboardPath);
    if (!leaderboard || leaderboard->realm.leaderboardStatus != "RANKED")
        return std::nullopt;
    auto curve = SyncGetScoreSaber<SSV3Curve>(fmt::format("realms/{}/pp-curve?leaderboardId={}", leaderboard->realm.realmId, leaderboard->id));
    if (!curve || !curve->maxPP)
        return std::nullopt;
    return PP::SSV3SongDiff{leaderboard->realm.stars.value_or(0), *curve->maxPP, std::move(curve->curve)};
}

static void GetMapInfoSSV3(BeatmapKey map, std::string hash) {
    std::string const characteristic = BeatmapCharacteristicExtensions::SerializedName(map.characteristic);
    // scoresaber difficulties are 1, 3, 5, 7, 9
    int const difficulty = (int) map.difficulty * 2 + 1;
    std::string const path = fmt::format("leaderboards/hash/{}/Solo{}/{}?realmId=PPv3", hash, characteristic, difficulty);

    std::thread([name = std::string(map.SerializedName()), path]() {
        auto song = RequestSSV3(path);
        logger.debug("got ss ppv3 info, ranked: {}", song.has_value());
        Engine::ScheduleMainThread([name, song = std::move(song)]() {
            if (requests[name].AddSsV3(song))
                requests.erase(name);
        });
    }).detach();
}

void PP::GetMapInfo(BeatmapKey map, std::function<void(std::optional<BLSongDiff>, std::optional<SSSongDiff>, std::optional<SSV3SongDiff>)> callback) {
    if (!callback)
        return;

    std::string const name = map.SerializedName();
    if (songCache.contains(name)) {
        auto const& [bl, ss, ssV3] = songCache[name];
        callback(bl, ss, ssV3);
        return;
    }
    if (requests.contains(name)) {
        requests[name].callbacks.emplace_back(std::move(callback));
        return;
    }

    std::string const id = map.levelId;
    std::string const hash = Songs::GetHash(id);
    if (hash.empty() || id.ends_with(" WIP")) {
        callback(std::nullopt, std::nullopt, std::nullopt);
        return;
    }

    logger.info("requesting PP info for {}", hash);

    requests.emplace(name, name).first->second.callbacks.emplace_back(std::move(callback));

    GetMapInfoBL(map, hash);
    GetMapInfoSS(map, hash);
    GetMapInfoSSV3(map, hash);
}
