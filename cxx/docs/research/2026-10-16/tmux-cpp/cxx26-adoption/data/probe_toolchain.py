"""Measure selected C++26 facilities without changing production inputs."""

import json
import subprocess
import time
from datetime import UTC, datetime
from pathlib import Path
from typing import TypedDict

RUN = Path("cxx/docs/research/2026-10-16/tmux-cpp/cxx26-adoption")
SCRATCH = Path("cxx/_build/cxx26-feature-probes")
SCRATCH.mkdir(parents=True, exist_ok=True)
CLANG = "cxx/_build/tools/llvm/bin/clang++"
GCC = "cxx/_build/tools/gcc/usr/bin/g++-15"
CASES = {
    "static_assert_message": (
        "#include <string_view>\n"
        'constexpr std::string_view name = "pane_id";\n'
        "static_assert(true, name);\n"
        "int main() {}"
    ),
    "delete_reason": (
        "#include <type_traits>\n"
        "struct Connection { Connection() = default; Connection(const "
        'Connection&) = delete("A connection owns its socket"); };\n'
        "static_assert(!std::is_copy_constructible_v<Connection>);\n"
        "int main() {}"
    ),
    "pack_indexing": (
        "#include <concepts>\n"
        "#include <cstddef>\n"
        "template<std::size_t I, class... T> using At = T...[I];\n"
        "static_assert(std::same_as<At<1, int, long>, long>);\n"
        "int main() {}"
    ),
    "charconv_boolean": (
        "#include <charconv>\n"
        'int main() { const char text[] = "12x"; int value = 0; const auto '
        "parsed = std::from_chars(text, text + 3, value); return parsed && "
        "parsed.ptr == text + 2 && value == 12 ? 0 : 1; }"
    ),
    "structured_binding_condition": (
        "#include <charconv>\n"
        'int main() { const char text[] = "12"; int value = 0; if (auto [end, '
        "error] = std::from_chars(text, text + 2, value)) return end == text + "
        "2 && value == 12 ? 0 : 1; return 2; }"
    ),
    "span_at": (
        "#include <span>\n"
        "#include <stdexcept>\n"
        "int main() { int values[] = {4}; std::span<int> view{values}; if "
        "(view.at(0) != 4) return 1; try { (void)view.at(1); } catch (const "
        "std::out_of_range&) { return 0; } return 2; }"
    ),
    "variant_member_visit": (
        "#include <variant>\n"
        "int main() { std::variant<int, long> value{12}; return "
        "value.visit([](auto number) { return number == 12 ? 0 : 1; }); }"
    ),
    "saturation_original_names": (
        "#include <numeric>\n"
        "#include <limits>\n"
        "static_assert(std::add_sat<unsigned>(std::numeric_limits<unsigned>::max(),"
        " 1) == std::numeric_limits<unsigned>::max());\n"
        "static_assert(std::sub_sat<unsigned>(0, 1) == 0);\n"
        "int main() {}"
    ),
    "saturation_current_names": (
        "#include <numeric>\n"
        "#include <limits>\n"
        "static_assert(std::saturating_add<unsigned>(std::numeric_limits<unsigned>::max(),"
        " 1) == std::numeric_limits<unsigned>::max());\n"
        "static_assert(std::saturating_sub<unsigned>(0, 1) == 0);\n"
        "int main() {}"
    ),
    "views_concat": (
        "#include <array>\n"
        "#include <ranges>\n"
        "int main() { std::array a{1, 2}; std::array b{3}; int sum = 0; for "
        "(int value : std::views::concat(a, b)) sum += value; return sum == 6 ?"
        " 0 : 1; }"
    ),
    "constexpr_stable_sort": (
        "#include <algorithm>\n"
        "#include <array>\n"
        "constexpr auto sorted = [] { std::array values{3, 1, 2}; "
        "std::stable_sort(values.begin(), values.end()); return values; }();\n"
        "static_assert(sorted[0] == 1 && sorted[2] == 3);\n"
        "int main() {}"
    ),
    "constexpr_structured_binding": (
        "#include <array>\n"
        "constexpr auto [first, second] = std::array{1, 2};\n"
        "static_assert(first == 1 && second == 2);\n"
        "int main() {}"
    ),
    "function_ref": (
        "#include <functional>\n"
        "int main() { auto callback = [] { return 42; }; "
        "std::function_ref<int()> reference{callback}; return reference() == 42"
        " ? 0 : 1; }"
    ),
    "inplace_vector": (
        "#include <inplace_vector>\n"
        "int main() { std::inplace_vector<int, 4> values; values.push_back(42);"
        " return values.front() == 42 ? 0 : 1; }"
    ),
    "optional_reference": (
        "#include <optional>\n"
        "int main() { int value = 42; std::optional<int&> reference{value}; "
        "return &*reference == &value ? 0 : 1; }"
    ),
    "execution_just": (
        "#include <execution>\nint main() { auto sender = std::execution::just(42); (void)sender; }"
    ),
    "reflection": ("#include <meta>\nconstexpr auto type = ^^int;\nint main() {}"),
    "contracts": (
        "int positive(int number) pre(number > 0) { return number; }\n"
        "int main() { return positive(1) == 1 ? 0 : 1; }"
    ),
}
NEGATIVE = {
    "static_assert_message_negative": (
        (
            "#include <string_view>\n"
            'constexpr std::string_view name = "duplicate pane_id";\n'
            "static_assert(false, name);"
        ),
        "duplicate pane_id",
    ),
    "delete_reason_negative": (
        (
            "struct Connection { Connection() = default; Connection(const "
            'Connection&) = delete("A connection owns its socket"); };\n'
            "int main() { Connection a; Connection b{a}; }"
        ),
        "A connection owns its socket",
    ),
}


class CommandResult(TypedDict):
    """Retain a probe command's exact output, status, and elapsed time."""

    arguments: list[str]
    exit: int
    stdout: str
    stderr: str
    wall_seconds: float


def invoke(arguments: list[str], source: str | None = None) -> CommandResult:
    """Capture status, diagnostics, and whole-command elapsed time."""
    started = time.perf_counter()
    result = subprocess.run(arguments, input=source, text=True, capture_output=True, timeout=30)
    return dict(
        arguments=arguments,
        exit=result.returncode,
        stdout=result.stdout,
        stderr=result.stderr,
        wall_seconds=time.perf_counter() - started,
    )


started = time.perf_counter()
recorded = datetime.now(UTC).isoformat()
toolchains = {}
probes = []
for name, compiler, standard in [
    ("clang26", CLANG, "c++26"),
    ("clang23", CLANG, "c++23"),
    ("gcc26", GCC, "c++26"),
]:
    identity = invoke([compiler, "--version"])
    macros = invoke(
        [compiler, f"-std={standard}", "-dM", "-E", "-x", "c++", "-"], "#include <version>\n"
    )
    search = invoke(
        [compiler, f"-std={standard}", "-E", "-v", "-x", "c++", "-"], "#include <version>\n"
    )
    toolchains[name] = dict(identity=identity, macros=macros, include_search=search)
    selected = (
        CASES
        if name != "clang23"
        else {
            key: CASES[key]
            for key in (
                "static_assert_message",
                "delete_reason",
                "pack_indexing",
                "charconv_boolean",
                "span_at",
                "variant_member_visit",
            )
        }
    )
    for feature, source in selected.items():
        path = SCRATCH / f"{feature}.cpp"
        path.write_text(source)
        executable = SCRATCH / f"{feature}-{name}"
        compiled = invoke(
            [compiler, f"-std={standard}", "-pedantic-errors", str(path), "-o", str(executable)]
        )
        executed = invoke([str(executable)]) if compiled["exit"] == 0 else None
        passed = executed is not None and executed["exit"] == 0
        probes.append(
            dict(
                toolchain=name,
                feature=feature,
                source=source,
                compile=compiled,
                execute=executed,
                passed=passed,
            )
        )
        print(f"{name} {feature}: {'PASS' if passed else 'UNAVAILABLE'}", flush=True)
    if name != "clang23":
        for feature, (source, expected) in NEGATIVE.items():
            result = invoke(
                [
                    compiler,
                    f"-std={standard}",
                    "-pedantic-errors",
                    "-fsyntax-only",
                    "-x",
                    "c++",
                    "-",
                ],
                source,
            )
            passed = result["exit"] != 0 and expected in result["stderr"]
            probes.append(
                dict(
                    toolchain=name, feature=feature, source=source, diagnostic=result, passed=passed
                )
            )
            print(f"{name} {feature}: {'PASS' if passed else 'FAIL'}", flush=True)
report = dict(
    recorded=recorded,
    toolchains=toolchains,
    probes=probes,
    wall_seconds=time.perf_counter() - started,
)
(RUN / "data/probes.json").write_text(json.dumps(report, indent=2) + "\n")
print("UNAVAILABLE records a rejected feature, not a project test failure.")
