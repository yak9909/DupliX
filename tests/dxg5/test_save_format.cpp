// Only the current unreleased save format is supported.
#include <string>

#include "dxg5/edit.h"
#include "dxg5/graph.h"
#include "test.h"

using namespace dx5;

TEST(save_format_requires_current_version)
{
    const Graph original = DefaultPreset().graph;
    const std::string saved = Serialize(original);
    Graph parsed;
    CHECK(Parse(saved, &parsed));
    CHECK(Serialize(parsed) == saved);
    for (int version : {-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 999}) {
        Graph untouched = original;
        std::string error;
        const std::string header = "DupliX graph " + std::to_string(version);
        CHECK(!Parse(header + saved.substr(saved.find('\n')), &untouched, &error));
        CHECK(!error.empty());
        CHECK(Serialize(untouched) == saved);
    }
}

TEST(save_format_preserves_unknown_lines_and_inputs)
{
    Graph graph = DefaultPreset().graph;
    const uint32_t id = graph.FindKey("g")->id;
    const std::string extra = "future_setting preserved\nin " + std::to_string(id) + " future_input const i:17\n";
    Graph parsed;
    CHECK(Parse(Serialize(graph) + extra, &parsed));
    CHECK(parsed.unknownLines == std::vector<std::string>{"future_setting preserved"});
    const Node* node = parsed.Find(id);
    CHECK(node && node->In("future_input") && node->In("future_input")->value.i == 17);
    CHECK(Serialize(parsed).find("future_input const i:17") != std::string::npos);
}

TEST(save_format_keeps_stored_values_and_formula_text)
{
    const std::string saved = "DupliX graph " + std::to_string(kFormatVersion) +
        "\nnode 1 set_scale 0 0 t\nin 1 scale const v:25,50,75\n"
        "node 2 expr 0 0 formula\ntext 2 arbitrary_name + m1\n";
    Graph parsed;
    CHECK(Parse(saved, &parsed));
    const Node* node = parsed.Find(1);
    CHECK(node && node->In("scale")->value.type == Type::Vector);
    CHECK(node && node->In("scale")->value.v.x == 25 && node->In("scale")->value.v.z == 75);
    const Node* formula = parsed.Find(2);
    CHECK(formula && formula->text == "arbitrary_name + m1");
    CHECK(formula && formula->inputs.empty());
}
