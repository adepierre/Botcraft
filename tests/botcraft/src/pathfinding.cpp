#include <catch2/catch_test_macros.hpp>

#include <botcraft/Game/World/World.hpp>
#include <botcraft/Game/AssetsManager.hpp>
#include <botcraft/AI/Tasks/PathfindingTask.hpp>


using namespace Botcraft;

const Blockstate* FindBlock(const std::string& name, const std::map<std::string, std::string>& variables = {})
{
    for (const Blockstate* b : AssetsManager::getInstance().GetBlockstates("minecraft:" + name))
    {
        bool match = true;
        for (const auto& [k, v] : variables)
        {
            if (b->GetVariableValue(k) != v)
            {
                match = false;
                break;
            }
        }
        if (match)
        {
            return b;
        }
    }

    throw std::runtime_error("No blockstate matching " + name + " with given variables values");
}

const Blockstate* FindDryBlock(const std::string& name)
{
#if PROTOCOL_VERSION < 347 /* < 1.13 */
    return FindBlock(name);
#else
    return FindBlock(name, { { "waterlogged", "false" } });
#endif
}

void Fill(std::map<Position, const Blockstate*>& blocks, const Position& from, const Position& to, const Blockstate* block)
{
    for (int x = from.x; x <= to.x; ++x)
    {
        for (int y = from.y; y <= to.y; ++y)
        {
            for (int z = from.z; z <= to.z; ++z)
            {
                blocks[Position(x, y, z)] = block;
            }
        }
    }
}

std::shared_ptr<World> BuildWorld(const std::map<Position, const Blockstate*>& blocks)
{
    AssetsManager& assets_manager = AssetsManager::getInstance();
    std::shared_ptr<World> world = std::make_shared<World>(false);

#if PROTOCOL_VERSION < 719 /* < 1.16 */
    const Dimension dimension = Dimension::Overworld;
#else
    const std::string dimension = "minecraft:overworld";
#endif

#if PROTOCOL_VERSION > 756 /* > 1.17.1 */
    world->SetDimensionMinY(dimension, 0);
    world->SetDimensionHeight(dimension, 256);
    world->SetCurrentDimension(dimension);
#endif

    for (const auto& [k, v] : blocks)
    {
        if (!world->IsLoaded(k))
        {
            world->LoadChunk(
                static_cast<int>(std::floor(k.x / static_cast<double>(CHUNK_WIDTH))),
                static_cast<int>(std::floor(k.z / static_cast<double>(CHUNK_WIDTH))),
                dimension
            );
        }
        world->SetBlock(k, v->GetId());
    }

    return world;
}

TEST_CASE("flat floor")
{
    std::map<Position, const Blockstate*> blocks;
    Fill(blocks, Position(0, 0, 0), Position(5, 0, 0), FindBlock("stone"));

    const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(5, 1, 0), 0, 0, 0, false, true);

    CHECK(path.size() == 5);
    CHECK(path.back().block == Position(5, 1, 0));
    CHECK(path.back().movement_type == MovementType::Walk);
}

TEST_CASE("allow_jump")
{
    std::map<Position, const Blockstate*> blocks;
    Fill(blocks, Position(0, 0, 0), Position(1, 0, 0), FindBlock("stone"));
    Fill(blocks, Position(3, 0, 0), Position(4, 0, 0), FindBlock("stone"));
    const std::shared_ptr<World> world = BuildWorld(blocks);

    CHECK(FindPath(world, Position(0, 1, 0), Position(4, 1, 0), 0, 0, 0, true, true).back().block == Position(4, 1, 0));
    CHECK(FindPath(world, Position(0, 1, 0), Position(4, 1, 0), 0, 0, 0, false, true).back().block != Position(4, 1, 0));
}

TEST_CASE("jump up one block")
{
    std::map<Position, const Blockstate*> blocks;
    Fill(blocks, Position(0, 0, 0), Position(1, 0, 0), FindBlock("stone"));
    blocks[Position(1, 1, 0)] = FindBlock("stone");

    CHECK(FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(1, 2, 0), 0, 0, 0, true, true).back().block == Position(1, 2, 0));
}

TEST_CASE("ladder")
{
    std::map<Position, const Blockstate*> blocks;
    blocks[Position(0, 0, 0)] = FindBlock("stone");
    Fill(blocks, Position(0, 1, 0), Position(0, 3, 0), FindDryBlock("ladder"));
    const std::shared_ptr<World> world = BuildWorld(blocks);

    SECTION("up")
    {
        const std::vector<PathStep> path = FindPath(world, Position(0, 1, 0), Position(0, 3, 0), 0, 0, 0, true, true);
        CHECK(path.size() == 2);
        CHECK(path.back().block == Position(0, 3, 0));
        CHECK(path.back().movement_type == MovementType::ClimbUp);
    }

    SECTION("down")
    {
        const std::vector<PathStep> path = FindPath(world, Position(0, 3, 0), Position(0, 1, 0), 0, 0, 0, true, true);
        CHECK(path.size() == 2);
        CHECK(path.back().block == Position(0, 1, 0));
        CHECK(path.back().movement_type == MovementType::ClimbDown);
    }
}

TEST_CASE("wall and carpet")
{
    SECTION("with carpet ok")
    {
        std::map<Position, const Blockstate*> blocks;
        Fill(blocks, Position(0, 0, 0), Position(1, 0, 0), FindBlock("stone"));
        blocks[Position(1, 1, 0)] = FindBlock("cobblestone_wall");
#if PROTOCOL_VERSION < 347 /* < 1.13 */
        // All carpet colours share the same block id before 1.13
        blocks[Position(1, 2, 0)] = FindBlock("carpet");
#else
        blocks[Position(1, 2, 0)] = FindBlock("white_carpet");
#endif
        CHECK(FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(1, 2, 0), 0, 0, 0, true, true).back().block == Position(1, 2, 0));
    }

    SECTION("without carpet nok")
    {
        std::map<Position, const Blockstate*> blocks;
        Fill(blocks, Position(0, 0, 0), Position(1, 0, 0), FindBlock("stone"));
        blocks[Position(1, 1, 0)] = FindBlock("cobblestone_wall");
        CHECK(FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(1, 2, 0), 0, 0, 0, true, true).back().block != Position(1, 2, 0));
    }
}

TEST_CASE("drop on block")
{
    SECTION("2 blocks ok")
    {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 4, 0)] = FindBlock("stone");
        blocks[Position(1, 2, 0)] = FindBlock("stone");
        CHECK(FindPath(BuildWorld(blocks), Position(0, 5, 0), Position(1, 3, 0), 0, 0, 0, true, true).back().block == Position(1, 3, 0));
    }

    SECTION("3 blocks nok")
    {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 4, 2)] = FindBlock("stone");
        blocks[Position(1, 1, 2)] = FindBlock("stone");
        CHECK(FindPath(BuildWorld(blocks), Position(0, 5, 2), Position(1, 2, 2), 0, 0, 0, true, true).back().block != Position(1, 2, 2));
    }
}

#if PROTOCOL_VERSION > 340 /* > 1.12.2 */
TEST_CASE("drop on waterlogged")
{
    const auto drop_on = [](const Blockstate* landing) {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 4, 0)] = FindBlock("stone");
        blocks[Position(1, 0, 0)] = landing;
        return FindPath(BuildWorld(blocks), Position(0, 5, 0), Position(1, 0, 0), 0, 0, 0, true, true);
    };

    SECTION("top is water")
    {
        const auto path = drop_on(FindBlock("oak_slab", { { "type", "bottom" },{ "waterlogged", "true" } }));
        REQUIRE(path.size() == 1);
        CHECK(path.back().block == Position(1, 0, 0));
        CHECK(path.back().feet_y == 0.5f);
    }

    SECTION("top is solid")
    {
        const auto path = drop_on(FindBlock("oak_slab", { { "type", "top" },{ "waterlogged", "true" } }));
        CHECK((path.empty() || path.back().block != Position(1, 1, 0)));
    }
}
#endif

TEST_CASE("dist_tolerance")
{
    std::map<Position, const Blockstate*> blocks;
    Fill(blocks, Position(0, 0, 0), Position(10, 0, 0), FindBlock("stone"));

    const std::vector<PathStep> path = FindPath(
        BuildWorld(blocks),
        Position(0, 1, 0), Position(10, 1, 0),
        3, 0, 0, false, true
    );

    CHECK(path.back().block == Position(7, 1, 0));
    CHECK(path.size() == 7);
}

TEST_CASE("jump up two blocks ahead")
{
    // Feet start at (0, 1, 0), the step up is at x = 2, and x = 1 holds the floor block under test
    const auto find_path = [](const Blockstate* middle_floor) {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 0, 0)] = FindBlock("stone");
        Fill(blocks, Position(2, 0, 0), Position(2, 1, 0), FindBlock("stone"));
        if (middle_floor != nullptr)
        {
            blocks[Position(1, 0, 0)] = middle_floor;
        }
        return FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(2, 2, 0), 0, 0, 0, true, true);
    };

    SECTION("gap big jump")
    {
        const auto path = find_path(nullptr);
        CHECK(path.size() == 1);
        CHECK(path.back().block == Position(2, 2, 0));
        CHECK(path.back().movement_type == MovementType::GapJump);
    }

    SECTION("solid floor then jump")
    {
        const auto path = find_path(FindBlock("stone"));
        REQUIRE(path.size() == 2);
        CHECK(path[0].block == Position(1, 1, 0));
        CHECK(path[1].block == Position(2, 2, 0));
        CHECK(path[0].movement_type == MovementType::Walk);
        CHECK(path[1].movement_type == MovementType::JumpMove);
    }

    SECTION("too low to jump up")
    {
#if PROTOCOL_VERSION < 347 /* < 1.13 */
        const auto path = find_path(FindBlock("carpet"));
#else
        const auto path = find_path(FindBlock("white_carpet"));
#endif
        CHECK(path.size() == 1);
        CHECK(path.back().block == Position(2, 2, 0));
    }

    SECTION("can't jump up")
    {
        const auto path = find_path(FindDryBlock("ladder"));
        CHECK(path.size() == 1);
        CHECK(path.back().block == Position(2, 2, 0));
    }
}

TEST_CASE("lily pad")
{
#if PROTOCOL_VERSION < 347 /* < 1.13 */
    const Blockstate* lily_pad = FindBlock("waterlily");
#else
    const Blockstate* lily_pad = FindBlock("lily_pad");
#endif

    SECTION("jump")
    {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 0, 0)] = FindBlock("water");
        blocks[Position(0, 1, 0)] = lily_pad;
        blocks[Position(2, 0, 0)] = FindBlock("stone");

        const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(2, 1, 0), 0, 0, 0, true, true);
        CHECK(path.size() == 1);
        CHECK(path.back().block == Position(2, 1, 0));
    }

    SECTION("step off")
    {
        std::map<Position, const Blockstate*> blocks;
        Fill(blocks, Position(0, 0, 0), Position(1, 0, 0), FindBlock("water"));
        blocks[Position(0, 1, 0)] = lily_pad;

        const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(1, 0, 0), 0, 0, 0, true, true);
        CHECK(path.back().block == Position(1, 0, 0));
    }
}

TEST_CASE("long search")
{
    std::map<Position, const Blockstate*> blocks;
    Fill(blocks, Position(0, 0, -40), Position(400, 0, 40), FindBlock("stone"));

    const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(400, 1, 0), 0, 0, 0, true, true);

    CHECK(path.back().block == Position(400, 1, 0));
    CHECK(path.size() == 400);
}

TEST_CASE("climb down out")
{
    std::map<Position, const Blockstate*> blocks;
    blocks[Position(0, 0, 0)] = FindBlock("stone");
    blocks[Position(0, 2, 0)] = FindDryBlock("ladder");

    const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 2, 0), Position(0, 1, 0), 0, 0, 0, true, true);
    REQUIRE(path.size() == 1);
    CHECK(path.back().block == Position(0, 1, 0));
    CHECK(path.back().movement_type == MovementType::Drop);
}

TEST_CASE("gap fall")
{
    SECTION("deep water")
    {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 14, 0)] = FindBlock("stone");
        blocks[Position(2, 2, 0)] = FindBlock("stone");
        Fill(blocks, Position(2, 3, 0), Position(2, 8, 0), FindBlock("water"));

        const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 15, 0), Position(2, 4, 0), 0, 0, 0, true, true);
        REQUIRE(path.size() == 1);
        CHECK(path.back().block == Position(2, 4, 0));
        CHECK(path.back().feet_y == 4.5f);
        CHECK(path.back().movement_type == MovementType::GapJump);
    }

    SECTION("single water block")
    {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 9, 0)] = FindBlock("stone");
        blocks[Position(2, 3, 0)] = FindBlock("water");

        const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 10, 0), Position(2, 3, 0), 0, 0, 0, true, true);
        CHECK((path.empty() || path.back().block != Position(2, 3, 0)));
    }
}

TEST_CASE("drop onto carpet wall")
{
    std::map<Position, const Blockstate*> blocks;
    blocks[Position(0, 4, 0)] = FindBlock("stone");
    blocks[Position(1, 1, 0)] = FindBlock("cobblestone_wall");
#if PROTOCOL_VERSION < 347 /* < 1.13 */
    blocks[Position(1, 2, 0)] = FindBlock("carpet");
#else
    blocks[Position(1, 2, 0)] = FindBlock("white_carpet");
#endif

    const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 5, 0), Position(1, 2, 0), 0, 0, 0, true, true);
    REQUIRE(path.size() == 1);
    CHECK(path.back().block == Position(1, 2, 0));
    CHECK(path.back().feet_y == 2.5f);
}

TEST_CASE("jump from chest")
{
    std::map<Position, const Blockstate*> blocks;
    blocks[Position(0, 0, 0)] = FindBlock("stone");
    blocks[Position(0, 1, 0)] = FindDryBlock("chest");
    Fill(blocks, Position(1, 0, 0), Position(1, 2, 0), FindBlock("stone"));

    const std::vector<PathStep> path = FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(1, 3, 0), 0, 0, 0, true, true);
    REQUIRE(path.size() == 1);
    CHECK(path.back().block == Position(1, 3, 0));
    CHECK(path.back().feet_y == 3.0f);
    CHECK(path.back().movement_type == MovementType::JumpMove);
}
