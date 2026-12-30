#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::VehicleCreator {
namespace {

/// The page around the web build offers what a recipe has in tables that begin with `NUMBERS`, `CHOICES` and `COLOURS`:
/// a line `name: ...` for each, with the choices as a list.
class PageTest : public testing::Test {
protected:
    void SetUp() override {
        std::ifstream file(MD_CREATOR_PAGE);
        ASSERT_TRUE(file);
        m_page.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }

    /// The table that `heading` begins, up to the line that ends it.
    [[nodiscard]] std::string table(const std::string& heading) const {
        const std::size_t start = m_page.find("const " + heading + " = {");
        EXPECT_NE(start, std::string::npos) << heading;
        return m_page.substr(start, m_page.find("\n};", start) - start);
    }

    /// The line of `lines` for `name`; empty when there is none.
    [[nodiscard]] static std::string lineOf(const std::string& lines, const std::string& name) {
        const std::size_t start = lines.find("\n    " + name + ": ");
        return start == std::string::npos ? std::string{}
                                          : lines.substr(start + 1, lines.find('\n', start + 1) - start);
    }

    /// What a line says is usual.
    [[nodiscard]] static double usualIn(const std::string& line) {
        const std::size_t start = line.find("usual: ");
        return start == std::string::npos ? -1000.0 : static_cast<double>(std::stod(line.substr(start + 7)));
    }

    [[nodiscard]] static double usualOf(std::string_view name) {
        return Vehicles::recipeValue({}, name).value_or(1000.0);
    }

    std::string m_page;
};

TEST_F(PageTest, OffersEveryNumberOfARecipe) {
    const std::string numbers = table("NUMBERS");
    for (const Vehicles::RecipeNumber& number : Vehicles::recipeNumbers()) {
        EXPECT_NEAR(usualIn(lineOf(numbers, std::string(number.m_name))), usualOf(number.m_name), 0.001)
            << number.m_name;
    }
    const auto lines = std::ranges::count(numbers, '\n');
    EXPECT_EQ(static_cast<std::size_t>(lines), Vehicles::recipeNumbers().size());
}

TEST_F(PageTest, OffersEveryChoiceOfARecipe) {
    const std::string choices = table("CHOICES");
    for (const Vehicles::RecipeChoice& choice : Vehicles::recipeChoices()) {
        const std::string line = lineOf(choices, std::string(choice.m_name));
        const std::string list = line.substr(std::min(line.find('['), line.size()));
        EXPECT_EQ(static_cast<std::size_t>(std::ranges::count(list, '\'')) / 2, choice.m_count) << choice.m_name;
        EXPECT_EQ(usualIn(line), usualOf(choice.m_name)) << choice.m_name;
    }
}

TEST_F(PageTest, OffersEveryColourOfARecipe) {
    const std::string colours = table("COLOURS");
    for (const std::string name :
         {"colour", "secondColour", "rimColour", "caliperColour", "seatColour", "sailColour", "sailSecondColour"}) {
        EXPECT_EQ(usualIn(lineOf(colours, name)), usualOf(name)) << name;
    }
}

}  // namespace
}  // namespace MakersDozen::VehicleCreator
