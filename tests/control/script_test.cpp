#include "FakeHost.h"
#include "control/script/Foreign.h"
#include "control/script/PlanText.h"
#include "control/script/ScriptEdit.h"
#include "control/script/Statements.h"
#include "plan/Notation.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cmath>

using namespace spritz;
using namespace spritz::control;
using spritz::control::test::FakeHost;
using Catch::Matchers::ContainsSubstring;

namespace
{
struct Script
{
    FakeHost host { false };
    plan::SetPlan plan = *host.state()->plan;

    std::string error (const std::string& script)
    {
        const auto result = control::edit ({ plan, host.tracks(), script, "claude", "" });
        return result ? "it worked" : result.error().message;
    }

    EditedPlan run (const std::string& script)
    {
        const auto result = control::edit ({ plan, host.tracks(), script, "claude", "because" });
        INFO (script << "\n" << (result ? "" : result.error().message));
        REQUIRE (result);
        return *result;
    }
};
}

TEST_CASE ("statements are read as they are written")
{
    const auto all = parseStatements ("a = add(t812, in=1, out=129)   # the start\nx7.out.vocals = 0 9-13:off; i9.gain -= 1.5\ni9.loop(33, len=4)\nhit('it''s', over=i7)\n\n# only words\nx7 i7@97 > i8@1 len=32 style='bass swap'");
    INFO ((all ? "" : all.error().message));
    REQUIRE (all);
    REQUIRE (all->size() == 6);
    CHECK ((*all)[0].binding == "a");
    CHECK ((*all)[0].arguments[1].name == "in");
    CHECK ((*all)[1].name == "out.vocals");
    CHECK ((*all)[1].value == "0 9-13:off");
    CHECK ((*all)[2].operation == '-');
    CHECK ((*all)[2].line == 2);
    CHECK ((*all)[3].object == "i9");
    CHECK ((*all)[5].kind == Statement::Kind::mix);

    CHECK ((*all)[3].kind == Statement::Kind::call);
    const auto quoted = parseStatements ("hit('it''s')\nhit('it\\'s')\nhit('')");
    REQUIRE (quoted);
    CHECK ((*quoted)[0].arguments[0].value == "it's");
    CHECK ((*quoted)[1].arguments[0].value == "it's");
    CHECK ((*quoted)[2].arguments[0].value.empty());
    CHECK (onOneLine ("x7.len = 32   # longer\n\n x7.why = 'a # b'\n") == "x7.len = 32; x7.why = 'a # b'");

    CHECK_FALSE (parseStatements ("add(t812"));
    CHECK_FALSE (parseStatements ("add(t812))"));
    CHECK_FALSE (parseStatements ("hit('impact"));
    CHECK_FALSE (parseStatements ("just words here"));
}

TEST_CASE_METHOD (Script, "tracks are added with a mix that fits")
{
    const auto r = run ("a = add(t812)\na.gain = -1");
    REQUIRE (r.plan.items.size() == 4);
    const auto& added = r.plan.items.back();
    CHECK (added.track == 812);
    CHECK (added.gainDb == -1);
    CHECK (added.author == "claude");
    CHECK (added.why == "because");
    const auto* mix = r.plan.mixInto (added.id);
    REQUIRE (mix != nullptr);
    CHECK (mix->from == 9);
    CHECK (std::fmod (mix->atBar, 8) == 0);
    CHECK (! mix->outLanes.empty());
}

TEST_CASE_METHOD (Script, "the tracks change where phrases begin, also in a short mix")
{
    const std::string line = "mix(i7, i8, len=4, style='echo out')";
    for (const auto& script : { line, line + "\n" + line })
    {
        const auto r = run (script);
        const auto* m = r.plan.mixOutOf (7);
        REQUIRE (m != nullptr);
        INFO (m->atBar << " > " << m->inBar << ", switch " << m->switchBar);
        CHECK (std::fmod (m->switchBar, 4) != 0);
        CHECK (std::fmod (m->atBar + m->switchBar, 8) == 0);
        CHECK (std::fmod (m->inBar + m->switchBar, 8) == 0);
        CHECK (m->atBar + m->bars <= 129);
    }

    const auto exact = run ("mix(i7, i8, at=98, in=2, len=4, style='echo out')");
    const auto* asked = exact.plan.mixOutOf (7);
    CHECK (asked->atBar == 97);
    CHECK (asked->inBar == 1);
}

TEST_CASE_METHOD (Script, "whatever is done to the order, neighbors stay connected")
{
    for (const auto* script : { "remove(i8)", "move(i9, before=i8)", "move(i7, after=i9)", "add(t812, after=i7)", "replace(i8, t812)", "remove(i7)", "remove(i9)", "remove(auto)",
                                "a = add(t812, after=i7)\nb = add(t90, after=a)\nremove(i8)\nmove(b, before=i7)" })
    {
        const auto r = run (script);
        INFO (script);
        REQUIRE (r.plan.mixes.size() + 1 == r.plan.items.size());
        for (std::size_t i = 0; i + 1 < r.plan.items.size(); ++i)
        {
            const auto* m = r.plan.mixOutOf (r.plan.items[i].id);
            REQUIRE (m != nullptr);
            CHECK (m->to == r.plan.items[i + 1].id);
        }
        CHECK (plan::compile (r.plan, host.tracks(), {}));
    }
}

TEST_CASE_METHOD (Script, "a lane that somebody wrote survives another length and style")
{
    auto r = run ("x7.out.vocals = 0 5:off\nx7.len = 32\nx7.style = 'long blend'");
    const auto* m = r.plan.mix (7);
    REQUIRE (m != nullptr);
    CHECK (m->bars == 32);
    const auto found = std::find_if (m->outLanes.begin(), m->outLanes.end(), [] (auto& l) { return l.param == "vocals"; });
    REQUIRE (found != m->outLanes.end());
    CHECK (! found->isFromStyle);
    CHECK (plan::print (*found) == "vocals = 0 5:off");
}

TEST_CASE_METHOD (Script, "all errors are told at once, with what would be right")
{
    const auto e = error ("i12.gain = 3\nx7.out.voc = off\nadd(t4711)\nremov(i8)\nx7.at = 999");
    CHECK_THAT (e, ContainsSubstring ("line 1:") && ContainsSubstring ("line 2:") && ContainsSubstring ("line 3:") && ContainsSubstring ("line 4:") && ContainsSubstring ("line 5:"));
    CHECK_THAT (e, ContainsSubstring ("vocals") && ContainsSubstring ("t4711") && ContainsSubstring ("remove"));
    CHECK_THAT (error (""), ContainsSubstring ("empty"));
}

TEST_CASE_METHOD (Script, "a mix that was printed can be sent back")
{
    for (auto& m : plan.mixes)
    {
        const auto r = run (mixText (m));
        const auto* back = r.plan.mix (m.id);
        REQUIRE (back != nullptr);
        CHECK (mixText (*back) == mixText (m));     // so its lanes still belong to the style
    }
}

TEST_CASE ("two people only collide where both changed the same thing")
{
    FakeHost host (false);
    const auto base = host.state()->revision;
    host.editAsPerson ("x7.at = 105\ni9.gain = -2");

    session::EditRequest r { "x8.len = 32", "Longer", "", { "claude", session::Permission::perform, false, 1 }, {} };
    r.base = base;
    CHECK (host.edit (r));

    r.script = "x7.at = 97";
    const auto both = host.edit (r);
    REQUIRE_FALSE (both);
    CHECK_THAT (both.error().message, ContainsSubstring ("you in r2") && ContainsSubstring ("x7.at"));
}

TEST_CASE ("what has been heard can't be changed")
{
    FakeHost host;
    host.advance (60 * 126.0 * 4 / 126 * 0.75);         // bar 45 or so
    session::EditRequest r { "", "Late", "", { "claude", session::Permission::perform, false, 1 }, {} };

    r.script = "x7.at = 17";
    auto late = host.edit (r);
    REQUIRE_FALSE (late);
    CHECK_THAT (late.error().message, ContainsSubstring ("fence") || ContainsSubstring ("late"));

    r.shiftIfLate = true;
    late = host.edit (r);
    INFO ((late ? "" : late.error().message));
    REQUIRE (late);
    CHECK (host.state()->plan->mix (7)->atBar * 4 >= host.fence().beat - 1);
    CHECK (! late->notices.empty());

    r.script = "i7.in = 9";
    CHECK_FALSE (host.edit (r));
    r.script = "i9.gain = -3";
    CHECK (host.edit (r));
}

TEST_CASE ("text of strangers can't leave its quotes or hide anything")
{
    CHECK (foreign ("a\nb\r\tc\x1b[31m\x7f").find_first_of ("\n\r\t\x1b\x7f") == std::string::npos);
    CHECK (foreign ("say \"ok\" \\") == "\"say \\\"ok\\\" \\\\\"");
    CHECK (foreign ("a\xe2\x80\xa8" "b\xe2\x80\xae" "c") == "\"a b c\"");                     // line separator, right to left
    CHECK (foreign ("x\xf3\xa0\x81\x81y") == "\"x y\"");                                      // invisible tag
    CHECK (foreign ("\xc3\xa9t\xc3\xa9") == "\"\xc3\xa9t\xc3\xa9\"");
    CHECK (foreign (std::string (500, 'x'), 80).size() < 90);
}
