#include "ModulePages.h"
#include "Drawing.h"

ModulePage modulePage (int module, int band)
{
    using namespace P;
    ModulePage page;
    auto perBand = [&] (int first)
    {
        for (int i = 0; i < 4; ++i)
            page.controls.push_back ({ first + i, draw::bandNames[i] });
    };
    switch (module)
    {
        case EQ:
        {
            const int q = eq0 + band * eqStride;
            page.controls = { { q + eqOn, "Band on" }, { q + eqType, "Shape" }, { q + eqFreq, "Frequency" }, { q + eqGain, "Gain" },
                { q + eqQ, "Q" }, { q + eqChan, "Channel" } };
            page.bands = eqBands;
            page.hint = "Drag a point to move it. Scroll over it for Q. Double-click to switch it off.";
            break;
        }
        case DynEQ:
        {
            const int q = deq0 + band * dqStride;
            page.controls = { { q + dqOn, "Band on" }, { q + dqType, "Shape" }, { q + dqFreq, "Frequency" }, { q + dqQ, "Q" },
                { q + dqThr, "Threshold" }, { q + dqRange, "Range" }, { q + dqAtt, "Attack" }, { q + dqRel, "Release" } };
            page.bands = deqBands;
            page.hint = "Range sets how far the band moves once it passes the threshold. Below zero cuts, above zero boosts.";
            break;
        }
        case Stabilizer:
            page.controls = { { stTarget, "Target" }, { stAmount, "Amount" }, { stSpeed, "Speed" }, { stRange, "Max change" } };
            page.hint = "Listens continuously and steers the tone toward the target.";
            break;
        case LowEnd:
            page.controls = { { leFreq, "Below" }, { leBalance, "Balance" }, { lePunch, "Punch" }, { leSustain, "Sustain" },
                { lePeak, "Peak control" } };
            page.hint = "Shapes only what sits below the crossover. Outer shape is peak, bright core is RMS.";
            break;
        case Impact:
            perBand (imAmt);
            page.controls.push_back ({ imSpeed, "Envelope" });
            page.hint = "Above zero sharpens transients. Below zero softens them.";
            break;
        case Dynamics:
        {
            const int q = dy0 + band * dyStride;
            page.controls = { { q + dyThr, "Threshold" }, { q + dyRatio, "Ratio" }, { q + dyAtt, "Attack" }, { q + dyRel, "Release" },
                { q + dyGain, "Band gain" }, { dyRms, "Detector" }, { dyMix, "Mix" } };
            page.bands = 4;
            page.hint = "Dashed lines are thresholds. Drag the dividers to move the crossovers.";
            break;
        }
        case Saturator:
            page.controls = { { exMode, "Character" }, { exDrive, "Drive" } };
            perBand (exAmt);
            page.controls.push_back ({ exMix, "Mix" });
            page.hint = "Drive warms the whole mix at matched loudness. The bands add harmonics to just that range.";
            break;
        case OTT:
            page.controls = { { otMix, "Mix" }, { otUp, "Upward" }, { otDown, "Downward" }, { otTime, "Time" } };
            page.hint =
                "Squashes loud sound and lifts quiet detail in three bands, at matched loudness. Time slows or speeds the reaction.";
            break;
        case Rumble:
            page.controls = { { rbSource, "Bass from" }, { rbAmount, "Amount" }, { rbThr, "Trigger" }, { rbGrit, "Grit" },
                { rbRel, "Release" }, { rbBelow, "Bass below" }, { rbTop, "Shake up to" } };
            page.hint =
                "When the bass hits, it shakes everything between the dividers. Above 50% the original starts to give way to the effect.";
            break;
        case Clipper:
            page.controls = { { cpThr, "Clip above" }, { cpSoft, "Softness" }, { cpMix, "Mix" } };
            page.hint = "In " ACCENT_NAME ": what gets shaved off. Catch only the tallest peaks here and the Maximizer has less to do.";
            break;
        case Imager:
            perBand (igWidth);
            page.controls.push_back ({ igStereoize, "Stereoize" });
            page.controls.push_back ({ igAll, "Width" });
            page.hint = "-100% is mono. Stereoize adds width to narrow material and disappears in mono.";
            break;
        default:
            page.controls = { { mxMode, "Mode" }, { mxThr, "Threshold" }, { mxCeil, "Ceiling" }, { mxChar, "Release" },
                { mxTrans, "Transients" }, { mxIndep, "Stereo indep." }, { mxTP, "True peak" } };
            page.hint = "Lower the threshold for more loudness. The white lines are the ceiling. Outer shape is peak, bright core is RMS.";
            break;
    }
    return page;
}
