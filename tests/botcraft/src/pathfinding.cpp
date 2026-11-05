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

    const auto path = FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(5, 1, 0), 0, 0, 0, false, true);

    CHECK(path.size() == 5);
    CHECK(path.back().first == Position(5, 1, 0));
}

TEST_CASE("allow_jump")
{
    std::map<Position, const Blockstate*> blocks;
    Fill(blocks, Position(0, 0, 0), Position(1, 0, 0), FindBlock("stone"));
    Fill(blocks, Position(3, 0, 0), Position(4, 0, 0), FindBlock("stone"));
    const std::shared_ptr<World> world = BuildWorld(blocks);

    CHECK(FindPath(world, Position(0, 1, 0), Position(4, 1, 0), 0, 0, 0, true, true).back().first == Position(4, 1, 0));
    CHECK(FindPath(world, Position(0, 1, 0), Position(4, 1, 0), 0, 0, 0, false, true).back().first != Position(4, 1, 0));
}

TEST_CASE("jump up one block")
{
    std::map<Position, const Blockstate*> blocks;
    Fill(blocks, Position(0, 0, 0), Position(1, 0, 0), FindBlock("stone"));
    blocks[Position(1, 1, 0)] = FindBlock("stone");

    CHECK(FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(1, 2, 0), 0, 0, 0, true, true).back().first == Position(1, 2, 0));
}

TEST_CASE("ladder")
{
    std::map<Position, const Blockstate*> blocks;
    blocks[Position(0, 0, 0)] = FindBlock("stone");
    Fill(blocks, Position(0, 1, 0), Position(0, 3, 0), FindBlock("ladder"));
    const std::shared_ptr<World> world = BuildWorld(blocks);

    SECTION("up")
    {
        const auto path = FindPath(world, Position(0, 1, 0), Position(0, 3, 0), 0, 0, 0, true, true);
        CHECK(path.size() == 2);
        CHECK(path.back().first == Position(0, 3, 0));
    }

    SECTION("down")
    {
        const auto path = FindPath(world, Position(0, 3, 0), Position(0, 1, 0), 0, 0, 0, true, true);
        CHECK(path.size() == 2);
        CHECK(path.back().first == Position(0, 1, 0));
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
        CHECK(FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(1, 2, 0), 0, 0, 0, true, true).back().first == Position(1, 2, 0));
    }

    SECTION("without carpet nok")
    {
        std::map<Position, const Blockstate*> blocks;
        Fill(blocks, Position(0, 0, 0), Position(1, 0, 0), FindBlock("stone"));
        blocks[Position(1, 1, 0)] = FindBlock("cobblestone_wall");
        CHECK(FindPath(BuildWorld(blocks), Position(0, 1, 0), Position(1, 2, 0), 0, 0, 0, true, true).back().first != Position(1, 2, 0));
    }
}

TEST_CASE("drop on block")
{
    SECTION("2 blocks ok")
    {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 4, 0)] = FindBlock("stone");
        blocks[Position(1, 2, 0)] = FindBlock("stone");
        CHECK(FindPath(BuildWorld(blocks), Position(0, 5, 0), Position(1, 3, 0), 0, 0, 0, true, true).back().first == Position(1, 3, 0));
    }

    SECTION("3 blocks nok")
    {
        std::map<Position, const Blockstate*> blocks;
        blocks[Position(0, 4, 2)] = FindBlock("stone");
        blocks[Position(1, 1, 2)] = FindBlock("stone");
        CHECK(FindPath(BuildWorld(blocks), Position(0, 5, 2), Position(1, 2, 2), 0, 0, 0, true, true).back().first != Position(1, 2, 2));
    }
}

TEST_CASE("dist_tolerance")
{
    std::map<Position, const Blockstate*> blocks;
    Fill(blocks, Position(0, 0, 0), Position(10, 0, 0), FindBlock("stone"));

    const auto path = FindPath(
        BuildWorld(blocks),
        Position(0, 1, 0), Position(10, 1, 0),
        3, 0, 0, false, true
    );

    CHECK(path.back().first == Position(7, 1, 0));
    CHECK(path.size() == 7);
}
