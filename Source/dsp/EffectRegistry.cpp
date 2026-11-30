#include "Effect.h"
#include "effects/Clip.h"
#include "effects/Colour.h"
#include "effects/Experimental.h"
#include "effects/FilterDynamics.h"
#include "effects/LoFi.h"
#include "effects/Motion.h"
#include "effects/Shape.h"

namespace dbank
{
namespace
{
    class EmptyEffect : public Effect
    {
    public:
        void process (float* const*, int, int, const EffectParams&, const ProcessContext&) override {}
    };

    template <class T>
    EffectInfo make (const char* id, const char* name, Category cat,
                     std::array<std::string, 3> labels,
                     std::array<float, 3> defaults = { 0.5f, 0.5f, 0.5f },
                     float defaultMix = 1.0f)
    {
        EffectInfo info;
        info.id = id;
        info.name = name;
        info.category = cat;
        info.labels = std::move (labels);
        info.defaults = defaults;
        info.defaultMix = defaultMix;
        info.create = [] { return std::unique_ptr<Effect> (new T()); };
        return info;
    }

    std::vector<EffectInfo> buildRegistry()
    {
        using C = Category;
        using namespace fx;
        std::vector<EffectInfo> r;

        // WICHTIG: Reihenfolge = gespeicherter Parameterwert. Neue Effekte NUR am Ende anhängen.
        r.push_back (make<EmptyEffect> ("empty", "- leer -", C::None, { "-", "-", "-" }));

        // 1. Colour
        r.push_back (make<Tape>        ("tape",         "Tape",              C::Colour, { "Drive", "Bias", "Speed" }, { 0.4f, 0.2f, 0.5f }));
        r.push_back (make<TubeTriode>  ("tube_triode",  "Tube Triode",       C::Colour, { "Drive", "Bias", "Warmth" }, { 0.4f, 0.3f, 0.3f }));
        r.push_back (make<TubePentode> ("tube_pentode", "Tube Pentode",      C::Colour, { "Drive", "Knee", "Bias" }, { 0.4f, 0.4f, 0.2f }));
        r.push_back (make<Transformer> ("transformer",  "Transformer",       C::Colour, { "Drive", "Iron", "Hysterese" }, { 0.4f, 0.5f, 0.3f }));
        r.push_back (make<Console>     ("console",      "Console Bus",       C::Colour, { "Drive", "Crosstalk", "Noise" }, { 0.4f, 0.2f, 0.0f }));
        r.push_back (make<Transistor>  ("transistor",   "Class-A Preamp",    C::Colour, { "Gain", "Low", "High" }, { 0.4f, 0.5f, 0.5f }));
        r.push_back (make<OpAmp>       ("opamp",        "Op-Amp",            C::Colour, { "Gain", "Rail", "Slew" }, { 0.4f, 0.6f, 0.2f }));
        r.push_back (make<Exciter>     ("exciter",      "Exciter",           C::Colour, { "Freq", "Amount", "Odd/Even" }, { 0.5f, 0.4f, 0.5f }));
        r.push_back (make<Harmonics>   ("harmonics",    "Harmonics",         C::Colour, { "2nd", "3rd", "4th+5th" }, { 0.3f, 0.2f, 0.0f }));
        r.push_back (make<SubBass>     ("subbass",      "Psycho Bass",       C::Colour, { "Freq", "Amount", "Character" }, { 0.4f, 0.4f, 0.5f }));

        // 2. Clip & Drive
        r.push_back (make<SoftClip>     ("softclip",     "Soft Clip",        C::Clip, { "Drive", "Knee", "Ceiling" }, { 0.4f, 0.3f, 1.0f }));
        r.push_back (make<HardClip>     ("hardclip",     "Hard Clip",        C::Clip, { "Drive", "Threshold", "Output" }, { 0.3f, 0.8f, 0.6f }));
        r.push_back (make<AsymClip>     ("asymclip",     "Asymmetric Clip",  C::Clip, { "Drive", "Bias", "Neg. Thr" }, { 0.4f, 0.65f, 0.5f }));
        r.push_back (make<Diode>        ("diode",        "Diode Clipper",    C::Clip, { "Drive", "Typ Ge>Si>LED", "Asym" }, { 0.4f, 0.4f, 0.0f }));
        r.push_back (make<Overdrive>    ("overdrive",    "Overdrive",        C::Clip, { "Drive", "Tone", "Mid" }, { 0.5f, 0.5f, 0.4f }));
        r.push_back (make<Distortion>   ("distortion",   "Distortion",       C::Clip, { "Gain", "Filter", "Bass Cut" }, { 0.5f, 0.4f, 0.3f }));
        r.push_back (make<Fuzz>         ("fuzz",         "Fuzz",             C::Clip, { "Fuzz", "Bias", "Tone" }, { 0.6f, 0.2f, 0.5f }));
        r.push_back (make<OctaveFuzz>   ("octavefuzz",   "Octave Fuzz",      C::Clip, { "Fuzz", "Octave", "Tone" }, { 0.5f, 0.7f, 0.5f }));
        r.push_back (make<Rectifier>    ("rectifier",    "Rectifier",        C::Clip, { "Half>Full", "Smooth", "Drive" }, { 1.0f, 0.2f, 0.2f }, 0.5f));
        r.push_back (make<Crossover>    ("crossover",    "Crossover Dist.",  C::Clip, { "Dead Zone", "Drive", "Smooth" }, { 0.3f, 0.3f, 0.2f }));
        r.push_back (make<DyingBattery> ("dyingbattery", "Dying Battery",    C::Clip, { "Sag", "Gate", "Drive" }, { 0.6f, 0.4f, 0.5f }));

        // 3. Shape & Fold
        r.push_back (make<TriangleFold>    ("trifold",   "Wavefolder",       C::Shape, { "Fold", "Symmetry", "Soft" }, { 0.3f, 0.5f, 0.3f }));
        r.push_back (make<SineFold>        ("sinefold",  "Sine Fold",        C::Shape, { "Fold", "Offset", "Blend" }, { 0.3f, 0.5f, 0.0f }));
        r.push_back (make<SergeFold>       ("sergefold", "Serge Folder",     C::Shape, { "Folds", "Symmetry", "Stages" }, { 0.3f, 0.5f, 0.3f }));
        r.push_back (make<Chebyshev>       ("chebyshev", "Chebyshev",        C::Shape, { "Order", "Amount", "Drive" }, { 0.0f, 0.5f, 0.2f }));
        r.push_back (make<PhaseDistortion> ("phasedist", "Phase Distortion", C::Shape, { "Amount", "Smooth", "Time" }, { 0.5f, 0.3f, 0.4f }));
        r.push_back (make<SlewLimiter>     ("slew",      "Slew Limiter",     C::Shape, { "Rise", "Fall", "Drive" }, { 0.5f, 0.5f, 0.0f }));

        // 4. Lo-Fi
        r.push_back (make<Bitcrusher>     ("bitcrusher", "Bitcrusher",       C::LoFi, { "Crush", "Dither", "Drive" }, { 0.5f, 0.0f, 0.0f }));
        r.push_back (make<Downsampler>    ("downsample", "Downsampler",      C::LoFi, { "Rate", "Jitter", "Anti-Alias" }, { 0.5f, 0.0f, 0.0f }));
        r.push_back (make<MuLaw>          ("mulaw",      "mu-Law",           C::LoFi, { "Amount", "Bits", "Drive" }, { 1.0f, 0.5f, 0.0f }));
        r.push_back (make<VintageSampler> ("sampler",    "Vintage Sampler",  C::LoFi, { "Rate", "Bits", "Filter" }, { 0.4f, 0.3f, 0.3f }));
        r.push_back (make<Vinyl>          ("vinyl",      "Vinyl",            C::LoFi, { "Crackle", "Noise", "Wear" }, { 0.4f, 0.3f, 0.3f }));
        r.push_back (make<NoiseLayer>     ("noise",      "Noise Layer",      C::LoFi, { "Level", "Colour", "Env Follow" }, { 0.3f, 0.5f, 0.5f }));

        // 5. Experimentell
        r.push_back (make<RingMod>            ("ringmod",     "Ring Modulator",   C::Experimental, { "Freq", "Sine>Square", "Drift" }, { 0.4f, 0.0f, 0.0f }, 0.5f));
        r.push_back (make<EnvelopeDrive>      ("envdrive",    "Envelope Drive",   C::Experimental, { "Sensitivity", "Release", "Depth" }, { 0.5f, 0.4f, 0.5f }));
        r.push_back (make<FeedbackDistortion> ("feedback",    "Feedback Dist.",   C::Experimental, { "Feedback", "Time", "Drive" }, { 0.5f, 0.3f, 0.3f }));
        r.push_back (make<CombResonator>      ("comb",        "Comb Resonator",   C::Experimental, { "Pitch", "Feedback", "Damping" }, { 0.5f, 0.7f, 0.3f }, 0.5f));
        r.push_back (make<SubOctave>          ("suboctave",   "Octaver",          C::Experimental, { "Sub", "Oct Up", "Tone" }, { 0.5f, 0.0f, 0.4f }));
        r.push_back (make<FrequencyShifter>   ("freqshift",   "Frequency Shifter",C::Experimental, { "Shift", "Feedback", "Drive" }, { 0.55f, 0.0f, 0.0f }, 0.5f));

        // 6. Motion
        r.push_back (make<Phaser>         ("phaser",     "Phaser",           C::Motion, { "Rate", "Depth", "Feedback" }, { 0.3f, 0.7f, 0.4f }));
        r.push_back (make<Flanger>        ("flanger",    "Flanger",          C::Motion, { "Rate", "Depth", "Feedback" }, { 0.25f, 0.6f, 0.7f }));
        r.push_back (make<Chorus>         ("chorus",     "Chorus",           C::Motion, { "Rate", "Depth", "Delay" }, { 0.35f, 0.5f, 0.4f }));
        r.push_back (make<Vibrato>        ("vibrato",    "Vibrato",          C::Motion, { "Rate", "Depth", "Shape" }, { 0.6f, 0.3f, 0.0f }));
        r.push_back (make<WowFlutter>     ("wowflutter", "Wow & Flutter",    C::Motion, { "Wow", "Flutter", "Drift" }, { 0.3f, 0.2f, 0.2f }));
        r.push_back (make<Tremolo>        ("tremolo",    "Tremolo",          C::Motion, { "Rate", "Depth", "Shape" }, { 0.5f, 0.5f, 0.0f }));
        r.push_back (make<AutoPan>        ("autopan",    "Auto-Pan",         C::Motion, { "Rate", "Depth", "Shape" }, { 0.4f, 0.6f, 0.0f }));
        r.push_back (make<AutoFilter>     ("autofilter", "Auto-Filter",      C::Motion, { "Cutoff", "Rate", "Resonance" }, { 0.5f, 0.4f, 0.4f }));
        r.push_back (make<EnvelopeFilter> ("envfilter",  "Auto-Wah",         C::Motion, { "Sensitivity", "Resonance", "Range" }, { 0.5f, 0.5f, 0.3f }));
        r.push_back (make<VowelFilter>    ("vowel",      "Vowel Filter",     C::Motion, { "Vowel", "Resonance", "LFO Rate" }, { 0.0f, 0.5f, 0.0f }));
        r.push_back (make<StereoWidener>  ("widener",    "Stereo Widener",   C::Motion, { "Width", "Haas", "Mono Bass" }, { 0.75f, 0.0f, 0.0f }));
        r.push_back (make<TranceGate>     ("gate_seq",   "Trance Gate",      C::Motion, { "Division", "Pattern", "Smooth" }, { 0.6f, 0.2f, 0.2f }));

        // 7. Filter
        r.push_back (make<DriveFilter> ("drivefilter", "Drive Filter",       C::Filter, { "Cutoff", "Resonance", "LP>BP>HP" }, { 0.6f, 0.4f, 0.0f }));
        r.push_back (make<Emphasis>    ("emphasis",    "Emphasis EQ",        C::Filter, { "Low Cut", "High Cut", "Tilt" }, { 0.0f, 0.0f, 0.5f }));

        // 8. Dynamik
        r.push_back (make<Compressor>      ("compressor", "Compressor",      C::Dynamics, { "Amount", "Speed", "Makeup" }, { 0.4f, 0.5f, 0.1f }));
        r.push_back (make<TransientShaper> ("transient",  "Transient Shaper",C::Dynamics, { "Attack", "Sustain", "Speed" }, { 0.6f, 0.5f, 0.5f }));
        r.push_back (make<NoiseGate>       ("noisegate",  "Noise Gate",      C::Dynamics, { "Threshold", "Release", "Range" }, { 0.3f, 0.4f, 1.0f }));

        return r;
    }
} // namespace

const std::vector<EffectInfo>& getEffectRegistry()
{
    static const std::vector<EffectInfo> registry = buildRegistry();
    return registry;
}

} // namespace dbank
