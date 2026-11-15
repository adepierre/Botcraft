#include "botcraft/AI/BehaviourClient.hpp"
#include "botcraft/AI/Blackboard.hpp"
#include "botcraft/AI/Tasks/PathfindingTask.hpp"
#include "botcraft/Game/Entities/EntityManager.hpp"
#include "botcraft/Game/Entities/LocalPlayer.hpp"
#include "botcraft/Game/Physics/PhysicsManager.hpp"
#include "botcraft/Game/World/World.hpp"
#include "botcraft/Network/NetworkManager.hpp"
#include "botcraft/Utilities/Logger.hpp"
#include "botcraft/Utilities/MiscUtilities.hpp"
#include "botcraft/Utilities/SleepUtilities.hpp"

#include <array>
#include <optional>
#include <unordered_map>

namespace Botcraft
{
    namespace
    {
        /// @brief Hold the cost to move one block in ticks
        namespace TickCost
        {
            constexpr float walk = 1.0f / (0.1f * 0.98f / (1.0f - 0.6f * 0.91f)); // speed * input / (1 - friction)
            constexpr float water_walk = 1.0f / (0.02f * 0.98f / (1.0f - 0.8f)); // water speed * input / (1 - water slow down)
            // Unused for now
            // constexpr float sprint = 1.0f / (0.13f * 0.98f / (1.0f - 0.6f * 0.91f));  // sprint speed * input / (1 - friction)
            // constexpr float sneak = 1.0f / (0.1f * 0.3f * 0.98f / (1.0f - 0.6f * 0.91f));  // sneak speed * input / (1 - friction)
            constexpr float ladder_up = 1.0f / ((0.2f - 0.08f) * 0.98f); // (climbing speed - gravity) * drag
            constexpr float ladder_down = 1.0f / 0.15f; // constant down speed in climbable
            constexpr float jump_up = 9.0f; // 9 ticks to jump and land on the next block
            constexpr float jump_penalty = 2.0f; // constant penalty to prevent jumping when not necessary
            constexpr float walk_off = 0.8f * walk; // 0.5 block + 0.3 player half width before starting to fall

            /// @brief Number of ticks to fall N blocks
            float FallTicks(const int n_blocks);

            /// @brief Tick heuristic used for A*
            float TickHeuristic(const int dx, const int dy, const int dz);
        }

        class PathfindingBlockstate
        {
        public:
            PathfindingBlockstate() = default;
            PathfindingBlockstate(const Blockstate* block, const Position& pos, const bool take_damage) : block(block)
            {
                height = pos.y;
                if (block == nullptr)
                {
                    flags = Flags::Empty;
                    return;
                }

                if (take_damage && block->IsHazardous())
                {
                    flags = Flags::Hazardous;
                    return;
                }

                if (block->IsFluidOrWaterlogged() && !block->IsSolid())
                {
                    flags = Flags::Climbable | Flags::Fluid;
                    return;
                }

                if (block->IsClimbable())
                {
                    flags = Flags::Climbable;
                    return;
                }

                if (block->IsSolid())
                {
                    flags = Flags::Solid;
                    const auto& colliders = block->GetCollidersAtPos(pos);
                    for (const auto& c : colliders)
                    {
                        height = std::max(static_cast<float>(c.GetMax().y), height);
                    }
                }
                else
                {
                    flags = Flags::Empty;
                }
            }

            const Blockstate* GetBlockstate() const { return block; }
            bool IsEmpty() const { return flags == Flags::Empty; }
            bool IsSolid() const { return (flags & Flags::Solid) != Flags::Empty; }
            bool IsHazardous() const { return (flags & Flags::Hazardous) != Flags::Empty; }
            bool IsClimbable() const { return (flags & Flags::Climbable) != Flags::Empty; }
            bool IsFluid() const { return (flags & Flags::Fluid) != Flags::Empty; }
            bool CanPassThrough() const { return !IsSolid() && !IsHazardous(); }
            bool CanLandOn() const { return !IsEmpty() && !IsHazardous(); }
            float GetHeight() const { return height; }

        private:
            const Blockstate* block = nullptr;
            float height = 0.0f;
            enum class Flags : unsigned char
            {
                Empty     = 0,
                Solid     = 1 << 0,
                Hazardous = 1 << 1,
                Climbable = 1 << 2,
                Fluid     = 1 << 3,
            } flags = Flags::Empty;

            friend constexpr Flags operator|(Flags a, Flags b) noexcept { return static_cast<Flags>(static_cast<unsigned char>(a) | static_cast<unsigned char>(b)); }
            friend constexpr Flags operator&(Flags a, Flags b) noexcept { return static_cast<Flags>(static_cast<unsigned char>(a) & static_cast<unsigned char>(b)); }
        };

        class BlockCache
        {
        public:
            BlockCache(const World& world, const bool take_damage) : world(world), take_damage(take_damage) { }

            const PathfindingBlockstate& Get(const Position& pos)
            {
                auto it = cache.find(pos);
                if (it == cache.end())
                {
                    it = cache.emplace(pos, PathfindingBlockstate(world.GetBlock(pos), pos, take_damage)).first;
                }
                return it->second;
            }

        private:
            const World& world;
            const bool take_damage;
            std::unordered_map<Position, PathfindingBlockstate> cache;
        };

        struct PosFloatPairHash
        {
        public:
            size_t operator()(const std::pair<Position, float>& p) const
            {
                size_t value = std::hash<Position>()(p.first);
                value ^= std::hash<float>()(p.second) + 0x9e3779b9 + (value << 6) + (value >> 2);
                return value;
            }
        };

        struct PathNode
        {
            std::pair<Position, float> pos; // <Block in which the feet are, feet height>
            float score; // distance from start + heuristic to goal

            PathNode(const std::pair<Position, float>& p, const float s)
            {
                pos = p;
                score = s;
            }

            bool operator>(const PathNode& rhs) const
            {
                return score > rhs.score;
            }
        };

        struct Candidate
        {
            Position block;
            float feet_y;
            float cost; // relative to the node being expanded
            MovementType movement_type;
        };

        struct CameFrom
        {
            std::pair<Position, float> pos; // previous pos + feet height
            MovementType movement_type = MovementType::Walk;
            float cost = 0.0f; // cost from the start of the path
        };

        struct ContextColumn
        {
            ContextColumn(BlockCache& cache, const Position& feet_pos) :
                headp1(cache.Get(feet_pos + Position(0, 2, 0))),
                head  (cache.Get(feet_pos + Position(0, 1, 0))),
                feet  (cache.Get(feet_pos)),
                feetm1(cache.Get(feet_pos + Position(0, -1, 0)))
            {

            }

            const PathfindingBlockstate& headp1;
            const PathfindingBlockstate& head;
            const PathfindingBlockstate& feet;
            const PathfindingBlockstate& feetm1;
        };

        struct Landing
        {
            Position block;
            float feet_y;
        };

        /// @brief Find where the feet are when in the block at pos
        /// @return The block containing the feet and the feet height
        Landing StandIn(BlockCache& cache, const Position& pos);

        /// @brief Find where the feet are when landing on the block at pos. On top for full blocks, inside it for partial blocks, fluids and climbables.
        Landing LandOn(BlockCache& cache, const Position& pos);

        /// @brief Number of blocks below the surface of a fluid reached when falling n_blocks (assuming braking by jumping in the water)
        int DiveDepth(const int n_blocks);

        /// @brief Fall from start onto the a non-empty block below. If take_damage, must be <= 3 blocks or land in a fluid or climbable to be accepted.
        /// A fluid doesn't stop the fall instantly, so depending on the height, the bot could go through the block
        /// @return std::nullopt if no valid block, else the block containing the feet and the feet height
        std::optional<Landing> Fall(BlockCache& cache, const Position& start, int fall_y, const int min_y, const bool take_damage);

        // These functions perform the expansion to get blocks we can reach from a node durint the A* search

        void VerticalMoves(
            const PathNode& from,
            const ContextColumn& here,
            const bool can_jump,
            BlockCache& cache,
            const int min_y,
            const bool take_damage,
            std::vector<Candidate>& out
        )
        {
            const Position& pos = from.pos.first;

            // Climb up the ladder or fluid we are in. With the feet in the middle of the climbable the block
            // above the head could be hit so check it's not hazardous (TODO: magma block would be fine though)
            if ( here.feet.IsClimbable() &&
                 here.head.IsClimbable() &&
                 here.headp1.CanPassThrough() &&
                !cache.Get(pos + Position(0, 3, 0)).IsHazardous()
            )
            {
                const Landing landing = StandIn(cache, pos + Position(0, 1, 0));
                out.push_back({ landing.block, landing.feet_y, TickCost::ladder_up, MovementType::ClimbUp });
            }

            // Jump from the ground into a climbable at head height
            if (can_jump &&
                here.head.IsClimbable() &&
                here.headp1.CanPassThrough() &&
                !cache.Get(pos + Position(0, 3, 0)).IsHazardous()
            )
            {
                const Landing landing = StandIn(cache, pos + Position(0, 1, 0));
                out.push_back({ landing.block, landing.feet_y, TickCost::ladder_up + TickCost::jump_penalty, MovementType::ClimbUp });
            }

            // Climb down
            if (!here.feet.IsSolid() && here.feetm1.IsClimbable())
            {
                const Landing landing = StandIn(cache, pos + Position(0, -1, 0));
                out.push_back({ landing.block, landing.feet_y, TickCost::ladder_down, MovementType::ClimbDown });
            }

            // Fall out of the bottom of the climbable we are in
            if (here.feet.IsClimbable() && here.feetm1.IsEmpty())
            {
                const std::optional<Landing> landing = Fall(cache, pos + Position(0, -2, 0), pos.y, min_y, take_damage);
                if (landing.has_value())
                {
                    out.push_back({ landing.value().block, landing.value().feet_y, TickCost::FallTicks(pos.y - landing.value().block.y), MovementType::Drop });
                }
            }
        }

        void HorizontalMoves(
            const PathNode& from, const Position& next_pos,
            const ContextColumn& here, const ContextColumn& next,
            const bool on_ground, const bool can_jump, const float step_height,
            BlockCache& cache,
            const int min_y, const bool take_damage,
            std::vector<Candidate>& out
        )
        {
            const int y = from.pos.first.y;
            const float feet_y = from.pos.second;
            // true if we can go higher on the next column
            const bool room_above = here.headp1.CanPassThrough() && here.head.IsEmpty() && next.headp1.CanPassThrough();

            // Jump on a partial block or in a climbable at head height
            // If we are on a high partial block and we jump on a
            // partial block we need one extra context head block
            const bool onto_top = next.head.GetHeight() + 1e-3f > y + 2;
            if (can_jump && room_above &&
                next.head.CanLandOn() &&
                next.head.GetHeight() - feet_y < 1.25f &&
                (!onto_top ||
                    (
                        cache.Get(from.pos.first + Position(0, 3, 0)).CanPassThrough() &&
                        cache.Get(next_pos + Position(0, 3, 0)).CanPassThrough()
                    )
                ) &&
                // in the middle of a climbable, lava above the head could be dangerous (TODO: magma block would be fine though)
                (!next.head.IsClimbable() || !cache.Get(next_pos + Position(0, 3, 0)).IsHazardous())
            )
            {
                const Landing landing = LandOn(cache, next_pos + Position(0, 1, 0));
                out.push_back({
                    landing.block,
                    landing.feet_y,
                    TickCost::jump_up + TickCost::jump_penalty,
                    MovementType::JumpMove
                });
            }

            // Step up or jump onto the block at feet height
            const bool step = next.feet.GetHeight() - feet_y < step_height;
            if (on_ground &&
                (step ? here.headp1.CanPassThrough() && next.headp1.CanPassThrough() : can_jump && room_above) &&
                next.head.CanPassThrough() &&
                next.feet.IsSolid() &&
                next.feet.GetHeight() - feet_y < 1.25f
            )
            {
                const Landing landing = LandOn(cache, next_pos);
                const bool needs_jump = next.feet.GetHeight() - here.feet.GetHeight() > 0.5f;
                out.push_back({
                    landing.block,
                    landing.feet_y,
                    needs_jump ? TickCost::jump_up + TickCost::jump_penalty : (next.head.IsFluid() ? TickCost::water_walk : TickCost::walk),
                    needs_jump ? MovementType::JumpMove : MovementType::Walk
                });
            }

            // Leave the fluid/climbable we are in to stand on the block at feet height
            if (here.feet.IsClimbable() &&
                here.head.CanPassThrough() &&
                here.headp1.CanPassThrough() &&
                next.headp1.CanPassThrough() &&
                next.head.CanPassThrough() &&
                next.feet.IsSolid() &&
                next.feet.GetHeight() < y + 1 + 1e-3f
            )
            {
                const Landing landing = LandOn(cache, next_pos);
                out.push_back({
                    landing.block,
                    landing.feet_y,
                    TickCost::ladder_up * std::max(0.0f, landing.feet_y - feet_y) + TickCost::walk,
                    MovementType::ClimbOut
                });
            }

            // Walk to the next column, down in a partial block or in a fluid/climbable
            if (next.head.CanPassThrough() &&
                next.feet.CanPassThrough() &&
                (next.feetm1.CanLandOn() || (next.feet.IsClimbable() && next.feetm1.IsEmpty())) &&
                // in the middle of a fluid/climbable, lava above the head could be dangerous
                (!next.feet.IsClimbable() || next.feetm1.IsSolid() || !next.headp1.IsHazardous())
            )
            {
                // If there is nothing to hold on to at feet height, we end up on/in the block below
                const Landing landing = next.feet.IsClimbable() && !next.feetm1.IsSolid() ? StandIn(cache, next_pos) : LandOn(cache, next_pos + Position(0, -1, 0));
                const bool drop = landing.block.y < y;
                out.push_back({
                    landing.block,
                    landing.feet_y,
                    drop ? TickCost::walk_off + TickCost::FallTicks(1) : (next.feet.IsFluid() ? TickCost::water_walk : TickCost::walk),
                    drop ? MovementType::Drop : MovementType::Walk
                });
            }

            // Walk off the edge and drop
            if (next.head.CanPassThrough() &&
                next.feet.IsEmpty() &&
                next.feetm1.IsEmpty()
            )
            {
                const std::optional<Landing> landing = Fall(cache, next_pos + Position(0, -2, 0), y, min_y, take_damage);
                if (landing.has_value())
                {
                    out.push_back({
                        landing.value().block,
                        landing.value().feet_y,
                        TickCost::walk_off + TickCost::FallTicks(y - landing.value().block.y),
                        MovementType::Drop
                    });
                }
            }
        }

        void GapJumps(
            const PathNode& from, const Position& next_next_pos,
            const ContextColumn& here, const ContextColumn& next,
            BlockCache& cache,
            const int min_y, const bool take_damage,
            std::vector<Candidate>& out
        )
        {
            const int y = from.pos.first.y;
            const float feet_y = from.pos.second;

            // We need room for the head and in the next column
            if (!here.headp1.CanPassThrough() ||
                !here.head.CanPassThrough() ||
                !next.headp1.CanPassThrough() ||
                !next.head.CanPassThrough() ||
                !next.feet.CanPassThrough()
            )
            {
                return;
            }

            // The next column can be walked on, no need to jump above it
            if (next.head.IsEmpty() &&
                next.feet.IsEmpty() &&
                next.feetm1.IsSolid() &&
                next.feetm1.GetHeight() + 1e-3f >= feet_y
            )
            {
                return;
            }

            const ContextColumn next_next(cache, next_next_pos);
            if (!next_next.headp1.CanPassThrough())
            {
                return;
            }

            if (!next_next.head.IsEmpty())
            {
                // Land in a partial block or in a climbable at head height
                if (next_next.head.CanLandOn() &&
                    next_next.head.GetHeight() - feet_y < 1.25f &&
                    next_next.head.GetHeight() + 1e-3f <= y + 2 && // the partial block case, would require extra head context, just skip it for now
                    // in the middle of a climbable, lava above the head could be dangerous (TODO: magma block would be fine though)
                    (!next_next.head.IsClimbable() || !cache.Get(next_next_pos + Position(0, 3, 0)).IsHazardous())
                )
                {
                    const Landing landing = StandIn(cache, next_next_pos + Position(0, 1, 0));
                    out.push_back({
                        landing.block,
                        landing.feet_y,
                        TickCost::jump_penalty + 2.0f * TickCost::walk,
                        MovementType::GapJump
                    });
                }
            }
            // Land on the block at feet height
            else if (!next_next.feet.IsEmpty())
            {
                if (next_next.feet.CanLandOn() && next_next.feet.GetHeight() - feet_y < 1.25f)
                {
                    const Landing landing = LandOn(cache, next_next_pos);
                    out.push_back({
                        landing.block,
                        landing.feet_y,
                        TickCost::jump_penalty + 2.0f * TickCost::walk,
                        MovementType::GapJump
                    });
                }
            }
            // Fall down
            else
            {
                // + 1 as the fall starts from the top of the jump
                const std::optional<Landing> landing = Fall(cache, next_next_pos + Position(0, -1, 0), y + 1, min_y, take_damage);
                if (landing.has_value())
                {
                    out.push_back({
                        landing.value().block,
                        landing.value().feet_y,
                        TickCost::jump_penalty + 2.0f * TickCost::walk + TickCost::FallTicks(y - landing.value().block.y),
                        MovementType::GapJump
                    });
                }
            }
        }
    }

    std::vector<PathStep> FindPath(
        const std::shared_ptr<World>& world,
        const Position& start, const Position& end,
        const int dist_tolerance, const int min_end_dist, const int min_end_dist_xz,
        const bool allow_jump, const bool take_damage, const float step_height
    )
    {
        constexpr int budget_visit = 15000;

        const int min_y = world->GetMinY();
        const std::array<Position, 4> neighbour_offsets = { Position(1, 0, 0), Position(-1, 0, 0), Position(0, 0, 1), Position(0, 0, -1) };
        std::priority_queue<PathNode, std::vector<PathNode>, std::greater<PathNode> > nodes_to_explore;
        std::unordered_map<std::pair<Position, float>, CameFrom, PosFloatPairHash> came_from;

        // Approximation of the remaining cost to reach the goal
        auto heuristic = [&](const Position& p) {
            const int dx = end.x - p.x;
            const int dy = end.y - p.y;
            const int dz = end.z - p.z;

            const int d = std::abs(dx) + std::abs(dy) + std::abs(dz);
            if (d == 0)
            {
                return 0.0f;
            }

            // Scale down the heuristic cost by dist_tolerance
            return TickCost::TickHeuristic(dx, dy, dz) * static_cast<float>(std::max(0, d - dist_tolerance)) / static_cast<float>(d);
        };

        BlockCache cache(*world, take_damage);

        nodes_to_explore.emplace(PathNode({ start, StandIn(cache, start).feet_y }, 0.0f));
        came_from[nodes_to_explore.top().pos] = { nodes_to_explore.top().pos, MovementType::Walk, 0.0f }; // start node, dummy movement

        std::vector<Candidate> candidates;
        std::optional<std::pair<Position, float>> found;
        int count_visit = 0;
        while (!nodes_to_explore.empty())
        {
            PathNode current_node = nodes_to_explore.top();
            nodes_to_explore.pop();

            // A cheaper way to this node has already been found
            const float current_cost = came_from[current_node.pos].cost;
            if (current_cost + heuristic(current_node.pos.first) < current_node.score)
            {
                continue;
            }

            // Close enough to the goal
            const int d_xz = std::abs(current_node.pos.first.x - end.x) + std::abs(current_node.pos.first.z - end.z);
            const int d = d_xz + std::abs(current_node.pos.first.y - end.y);
            if (d <= dist_tolerance && d >= min_end_dist && d_xz >= min_end_dist_xz)
            {
                found = current_node.pos;
                break;
            }

            // If we exceeded the search budget
            if (++count_visit > budget_visit)
            {
                break;
            }

            candidates.clear();

            // Get the state around the player in the given location
            const ContextColumn here(cache, current_node.pos.first);
            const bool on_ground = here.feet.IsSolid() || (here.feet.IsEmpty() && here.feetm1.IsSolid());
            const bool can_jump = on_ground && here.feet.GetBlockstate() != nullptr && here.feet.GetBlockstate()->CanJumpWhenFeetInside();

            // Check all possible vertical moves
            VerticalMoves(
                current_node,
                here,
                can_jump,
                cache,
                min_y,
                take_damage,
                candidates
            );

            // For each neighbour
            for (const Position& offset : neighbour_offsets)
            {
                const Position next_location = current_node.pos.first + offset;
                const ContextColumn next(cache, next_location);

                HorizontalMoves(
                    current_node, next_location,
                    here, next,
                    on_ground, can_jump, step_height,
                    cache,
                    min_y, take_damage,
                    candidates
                );

                if (allow_jump && can_jump)
                {
                    GapJumps(
                        current_node, next_location + offset,
                        here, next,
                        cache,
                        min_y, take_damage,
                        candidates
                    );
                }
            }

            for (const Candidate& c : candidates)
            {
                const std::pair<Position, float> new_pos = { c.block, c.feet_y };
                const float new_cost = current_cost + c.cost;
                const auto it = came_from.find(new_pos);
                if (it == came_from.end() || new_cost < it->second.cost)
                {
                    nodes_to_explore.emplace(PathNode(new_pos, new_cost + heuristic(new_pos.first)));
                    came_from[new_pos] = { current_node.pos, c.movement_type, new_cost };
                }
            }
        }

        // If search found a node we know it'll be close to the cheapest one (not exactly due to the heuristics being approximate)
        auto it_end_path = found.has_value() ? came_from.find(found.value()) : came_from.begin();
        // Otherwise, take the closest one to the goal, cheapest cost on ties
        if (!found.has_value())
        {
            int best_dist = std::numeric_limits<int>::max();
            for (auto it = came_from.begin(); it != came_from.end(); ++it)
            {
                const Position diff = it->first.first - end;
                const int d_xz = std::abs(diff.x) + std::abs(diff.z);
                const int d = d_xz + std::abs(diff.y);
                if (
                    d >= min_end_dist &&
                    d_xz >= min_end_dist_xz &&
                    (d < best_dist || (d == best_dist && it->second.cost < it_end_path->second.cost))
                )
                {
                    best_dist = d;
                    it_end_path = it;
                }
            }
        }

        std::deque<PathStep> output_deque;
        output_deque.push_front({ it_end_path->first.first, it_end_path->first.second, it_end_path->second.movement_type });
        while (it_end_path->second.pos.first != start)
        {
            it_end_path = came_from.find(it_end_path->second.pos);
            output_deque.push_front({ it_end_path->first.first, it_end_path->first.second, it_end_path->second.movement_type });
        }

        return std::vector<PathStep>(output_deque.begin(), output_deque.end());
    }

    namespace
    {
#if PROTOCOL_VERSION < 767 /* < 1.21 */
        // a75f87e0-0583-435b-847a-cf0c18ede2d1
        static constexpr std::array<unsigned char, 16> botcraft_pathfinding_speed_key = { 0xA7, 0x5F, 0x87, 0xE0, 0x05, 0x83, 0x43, 0x5B, 0x84, 0x7A, 0xCF, 0x0C, 0x18, 0xED, 0xE2, 0xD1 };
#else
        static const std::string botcraft_pathfinding_speed_key = "botcraft:speed";
#endif

        bool Move(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step, const bool sprint);

        void AdjustPosSpeed(BehaviourClient& client, const Vector3<double>& target);
    }

    Status GoToImpl(BehaviourClient& client, const Vector3<double>& goal, const int dist_tolerance, const int min_end_dist, const int min_end_dist_xz, const bool allow_jump, const bool sprint, float speed_factor)
    {
        if (min_end_dist > dist_tolerance)
        {
            LOG_WARNING("GoTo.min_end_dist should be <= dist_tolerance if you want pathfinding to work as expected");
        }
        if (min_end_dist_xz > dist_tolerance)
        {
            LOG_WARNING("GoTo.min_end_dist_xz should be <= dist_tolerance if you want pathfinding to work as expected");
        }
        if (speed_factor <= 0.0f)
        {
            LOG_WARNING("GoTo.speed_factor should be >0 or the bot won't move. Setting it to default value of 1.0");
            speed_factor = 1.0f;
        }
        std::shared_ptr<LocalPlayer> local_player = client.GetLocalPlayer();
        const Position goal_block = goal.ToBlockPos();

        Utilities::OnEndScope botcraft_speed_modifier_remover([&]() {
            local_player->RemoveAttributeModifier(EntityAttribute::Type::MovementSpeed, botcraft_pathfinding_speed_key);
        });

        // Don't bother with pathfinding in spectator mode, directly go to the goal
        if (local_player->GetGameMode() == GameType::Spectator)
        {
            const Vector3<double> target(0.5 + goal_block.x, 0.5 + goal_block.y, 0.5 + goal_block.z);
            const double square_half_width = local_player->GetWidth() * local_player->GetWidth() / 4.0;
            const double dist = std::sqrt((target - local_player->GetPosition()).SqrNorm());
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
            if (Utilities::YieldForCondition([&]() -> bool
                {
                    if (!local_player->GetDirtyInputs())
                    {
                        local_player->LookAt(target, true);
                        local_player->SetInputsForward(1.0);
                    }

                    return local_player->GetPosition().SqrDist(target) < square_half_width;
                }, client, dist * 20.0 * ms_per_tick))
            {
                AdjustPosSpeed(client, goal);
                return Status::Success;
            }
            else
            {
                return Status::Failure;
            }
        }

        std::shared_ptr<World> world = client.GetWorld();
#if PROTOCOL_VERSION > 765 /* > 1.20.4 */
        const float step_height = static_cast<float>(local_player->GetAttributeStepHeightValue());
#else
        const float step_height = 0.6f;
#endif

        // Get the position, we add 0.25 to Y in case we are at X.97 instead of X+1.
        // Not when floating in a fluid/climbable, as the feet are around the middle of the block
        const auto get_current_position = [&]() {
            const bool floating = (local_player->IsInFluid() || local_player->IsClimbing()) && !local_player->GetOnGround();
            return (local_player->GetPosition() + Vector3<double>(0.0, floating ? 0.0 : 0.25, 0.0)).ToBlockPos();
        };

        Position current_position;
        do
        {
            if (StopFlying(client) == Status::Failure)
            {
                return Status::Failure;
            }

            // Wait until we are on the ground or climbing
            const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
            while (!local_player->GetOnGround() && !local_player->IsClimbing() && !local_player->IsInFluid())
            {
                if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count() >= 40.0 * ms_per_tick)
                {
                    LOG_WARNING("Timeout waiting for the bot to land on the floor between two block move. Staying at " << local_player->GetPosition());
                    return Status::Failure;
                }
                client.Yield();
            }

            current_position = get_current_position();

            std::vector<PathStep> path;
            const bool is_goal_loaded = world->IsLoaded(goal_block);

            const int current_diff_xz = std::abs(goal_block.x - current_position.x) + std::abs(goal_block.z - current_position.z);
            const int current_diff = current_diff_xz + std::abs(goal_block.y - current_position.y);
            // Path finding step
            if (!is_goal_loaded)
            {
                LOG_INFO('[' << client.GetNetworkManager()->GetMyName() << "] Current goal position " << goal_block << " is either air or not loaded, trying to get closer to load the chunk");
                Vector3<double> goal_direction(goal_block.x - current_position.x, goal_block.y - current_position.y, goal_block.z - current_position.z);
                goal_direction.Normalize();
                path = FindPath(
                    world,
                    current_position,
                    current_position + Position(
                        static_cast<int>(goal_direction.x * 32.0),
                        static_cast<int>(goal_direction.y * 32.0),
                        static_cast<int>(goal_direction.z * 32.0)
                    ),
                    dist_tolerance, min_end_dist, min_end_dist_xz,
                    allow_jump, !local_player->GetInvulnerable(), step_height
                );
            }
            else
            {
                if (dist_tolerance && current_diff <= dist_tolerance && current_diff >= min_end_dist && current_diff_xz >= min_end_dist_xz)
                {
                    AdjustPosSpeed(client, goal);
                    return Status::Success;
                }
                path = FindPath(
                    world,
                    current_position, goal_block,
                    dist_tolerance, min_end_dist, min_end_dist_xz,
                    allow_jump, !local_player->GetInvulnerable(), step_height
                );
            }

            if (path.size() == 0 || path.back().block == current_position)
            {
                if (!dist_tolerance && current_diff > 0)
                {
                    LOG_WARNING("Pathfinding cannot find a better position than " << current_position << " (asked " << goal_block << "). Staying there.");
                    return Status::Failure;
                }
                else if (!dist_tolerance)
                {
                    AdjustPosSpeed(client, goal);
                    return Status::Success;
                }
                else
                {
                    if (current_diff <= dist_tolerance)
                    {
                        AdjustPosSpeed(client, goal);
                        return Status::Success;
                    }
                    else
                    {
                        return Status::Failure;
                    }
                }
            }
            // To avoid going back and forth two positions that are at the same distance of an unreachable goal
            else if (current_diff >= min_end_dist && current_diff_xz >= min_end_dist_xz && std::abs(goal_block.x - path.back().block.x) + std::abs(goal_block.y - path.back().block.y) + std::abs(goal_block.z - path.back().block.z) >= current_diff)
            {
                LOG_WARNING("Pathfinding cannot find a better position than " << current_position << " (asked " << goal_block << "). Staying there.");
                return Status::Failure;
            }

            for (int i = 0; i < path.size(); ++i)
            {
                // Basic verification to check we won't try to walk on air.
                // If so, it means some blocks have changed, better to
                // recompute a new path
                const Blockstate* next_target = world->GetBlock(path[i].block);
                const Blockstate* below = world->GetBlock(path[i].block + Position(0, -1, 0));
                if ((next_target == nullptr || (!next_target->IsClimbable() && !next_target->IsFluid())) &&
                    (below == nullptr || below->IsAir()))
                {
                    break;
                }

                // Set before every move (in case the server sent a replacement set of modifiers, botcraft one wouldn't be part of it so it would be removed)
                if (speed_factor != 1.0f)
                {
                    local_player->SetAttributeModifier(
                        EntityAttribute::Type::MovementSpeed,
                        botcraft_pathfinding_speed_key,
                        EntityAttribute::Modifier{
                            speed_factor - 1.0f, // -1 as MultiplyTotal will multiply by (1.0 + x)
                            EntityAttribute::Modifier::Operation::MultiplyTotal
                        });
                }

                // If something went wrong, break and replan the whole path to the goal
                if (!Move(client, local_player, path[i], sprint) || local_player->GetFlying())
                {
                    break;
                }
                // Otherwise just update current position for
                // next move
                else
                {
                    current_position = get_current_position();
                }
            }
        } while (current_position != goal_block);

        AdjustPosSpeed(client, goal);
        return Status::Success;
    }

    Status GoTo(BehaviourClient& client, const Position& goal, const int dist_tolerance, const int min_end_dist, const int min_end_dist_xz, const bool allow_jump, const bool sprint, const float speed_factor)
    {
        constexpr std::array variable_names = {
            "GoTo.goal",
            "GoTo.dist_tolerance",
            "GoTo.min_end_dist",
            "GoTo.min_end_dist_xz",
            "GoTo.allow_jump",
            "GoTo.sprint",
            "GoTo.speed_factor"
        };

        Blackboard& blackboard = client.GetBlackboard();

        blackboard.Trace(variable_names[0], goal);
        blackboard.Trace(variable_names[1], dist_tolerance);
        blackboard.Trace(variable_names[2], min_end_dist);
        blackboard.Trace(variable_names[3], min_end_dist_xz);
        blackboard.Trace(variable_names[4], allow_jump);
        blackboard.Trace(variable_names[5], sprint);
        blackboard.Trace(variable_names[6], speed_factor);

        return GoToImpl(client, Vector3<double>(goal.x + 0.5, goal.y, goal.z + 0.5), dist_tolerance, min_end_dist, min_end_dist_xz, allow_jump, sprint, speed_factor);
    }

    Status GoToBlackboard(BehaviourClient& client)
    {
        constexpr std::array variable_names = {
            "GoTo.goal",
            "GoTo.dist_tolerance",
            "GoTo.min_end_dist",
            "GoTo.min_end_dist_xz",
            "GoTo.allow_jump",
            "GoTo.sprint",
            "GoTo.speed_factor"
        };

        Blackboard& blackboard = client.GetBlackboard();

        // Mandatory
        const Position& goal = blackboard.Get<Position>(variable_names[0]);

        // Optional
        const int dist_tolerance = blackboard.Get(variable_names[1], 0);
        const int min_end_dist = blackboard.Get(variable_names[2], 0);
        const int min_end_dist_xz = blackboard.Get(variable_names[3], 0);
        const bool allow_jump = blackboard.Get(variable_names[4], true);
        const bool sprint = blackboard.Get(variable_names[5], true);
        const float speed_factor = blackboard.Get(variable_names[6], 1.0f);

        return GoToImpl(client, Vector3<double>(goal.x + 0.5, goal.y, goal.z + 0.5), dist_tolerance, min_end_dist, min_end_dist_xz, allow_jump, sprint, speed_factor);
    }

    Status GoToDouble(BehaviourClient& client, const Vector3<double>& goal, const bool allow_jump, const bool sprint, const float speed_factor)
    {
        constexpr std::array variable_names = {
            "GoToDouble.goal",
            "GoToDouble.allow_jump",
            "GoToDouble.sprint",
            "GoToDouble.speed_factor"
        };

        Blackboard& blackboard = client.GetBlackboard();

        blackboard.Trace(variable_names[0], goal);
        blackboard.Trace(variable_names[1], allow_jump);
        blackboard.Trace(variable_names[2], sprint);
        blackboard.Trace(variable_names[3], speed_factor);

        return GoToImpl(client, goal, 0, 0, 0, allow_jump, sprint, speed_factor);
    }

    Status GoToDoubleBlackboard(BehaviourClient& client)
    {
        constexpr std::array variable_names = {
            "GoToDouble.goal",
            "GoToDouble.allow_jump",
            "GoToDouble.sprint",
            "GoToDouble.speed_factor"
        };

        Blackboard& blackboard = client.GetBlackboard();

        // Mandatory
        const Vector3<double>& goal = blackboard.Get<Vector3<double>>(variable_names[0]);

        // Optional
        const bool allow_jump = blackboard.Get(variable_names[1], true);
        const bool sprint = blackboard.Get(variable_names[2], true);
        const float speed_factor = blackboard.Get(variable_names[3], 1.0f);

        return GoToImpl(client, goal, 0, 0, 0, allow_jump, sprint, speed_factor);
    }


    Status LookAtImpl(BehaviourClient& client, const Vector3<double>& target, const bool set_pitch, const bool sync_to_server)
    {
        client.GetLocalPlayer()->LookAt(target, set_pitch);

        if (!sync_to_server)
        {
            return Status::Success;
        }

        return SyncPosRotToServer(client);
    }

    Status LookAt(BehaviourClient& client, const Vector3<double>& target, const bool set_pitch, const bool sync_to_server)
    {
        const std::array variable_names = {
            "LookAt.target",
            "LookAt.set_pitch",
            "LookAt.sync_to_server",
        };

        Blackboard& blackboard = client.GetBlackboard();

        blackboard.Trace(variable_names[0], target);
        blackboard.Trace(variable_names[1], set_pitch);
        blackboard.Trace(variable_names[2], sync_to_server);

        return LookAtImpl(client, target, set_pitch, sync_to_server);
    }

    Status LookAtBlackboard(BehaviourClient& client)
    {
        const std::array variable_names = {
            "LookAt.target",
            "LookAt.set_pitch",
            "LookAt.sync_to_server",
        };

        Blackboard& blackboard = client.GetBlackboard();

        // Mandatory
        const Vector3<double>& target = blackboard.Get<Vector3<double>>(variable_names[0]);

        // Optional
        const bool set_pitch = blackboard.Get(variable_names[1], true);
        const bool sync_to_server = blackboard.Get(variable_names[2], true);

        return LookAtImpl(client, target, set_pitch, sync_to_server);
    }

    Status StartFlying(BehaviourClient& client)
    {
        std::shared_ptr<LocalPlayer> local_player = client.GetLocalPlayer();
        const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
        if (!local_player->GetMayFly())
        {
            return Status::Failure;
        }

        if (local_player->GetFlying())
        {
            return Status::Success;
        }

        local_player->SetInputsJump(true);
        if (!Utilities::YieldForCondition([&]() -> bool
            {
                return !local_player->GetDirtyInputs();
            }, client, 3.0 * ms_per_tick))
        {
            return Status::Failure;
        }
        local_player->SetInputsJump(false);
        if (!Utilities::YieldForCondition([&]() -> bool
            {
                return !local_player->GetDirtyInputs();
            }, client, 3.0 * ms_per_tick))
        {
            return Status::Failure;
        }
        local_player->SetInputsJump(true);
        if (!Utilities::YieldForCondition([&]() -> bool
            {
                return !local_player->GetDirtyInputs();
            }, client, 3.0 * ms_per_tick))
        {
            return Status::Failure;
        }

        return local_player->GetFlying() ? Status::Success : Status::Failure;
    }

    Status StopFlying(BehaviourClient& client)
    {
        std::shared_ptr<LocalPlayer> local_player = client.GetLocalPlayer();
        const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
        if (!local_player->GetFlying())
        {
            return Status::Success;
        }

        local_player->SetInputsJump(true);
        if (!Utilities::YieldForCondition([&]() -> bool
            {
                return !local_player->GetDirtyInputs();
            }, client, 3.0 * ms_per_tick))
        {
            return Status::Failure;
        }
        local_player->SetInputsJump(false);
        if (!Utilities::YieldForCondition([&]() -> bool
            {
                return !local_player->GetDirtyInputs();
            }, client, 3.0 * ms_per_tick))
        {
            return Status::Failure;
        }
        local_player->SetInputsJump(true);
        if (!Utilities::YieldForCondition([&]() -> bool
            {
                return !local_player->GetDirtyInputs();
            }, client, 3.0 * ms_per_tick))
        {
            return Status::Failure;
        }

        return local_player->GetFlying() ? Status::Failure : Status::Success;
    }

    Status SyncPosRotToServer(BehaviourClient& client)
    {
        std::shared_ptr<LocalPlayer> local_player = client.GetLocalPlayer();
        const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
        // Wait for next physics update
        local_player->SetDirtyInputs();
        return Utilities::YieldForCondition([&] {
            return !local_player->GetDirtyInputs();
        }, client, 5.0 * ms_per_tick) ? Status::Success : Status::Failure;
    }

    namespace
    {
        namespace TickCost
        {
            float FallTicks(const int n_blocks)
            {
                if (n_blocks < 0)
                {
                    return 0.0f;
                }

                // One entry per fall height, vanilla is never higher than 384 blocks but fallback to terminal velocity if necessary
                static constexpr std::array<float, 385> fall = []() {
                    std::array<float, 385> table{};
                    float v_y = -0.08f * 0.98f; // gravity * drag
                    float fallen = 0.0f;
                    int ticks = 0;
                    for (int n = 1; n < static_cast<int>(std::size(table)); ++n)
                    {
                        while (fallen < static_cast<float>(n))
                        {
                            fallen -= v_y;
                            v_y = (v_y - 0.08f) * 0.98f;
                            ++ticks;
                        }
                        table[n] = static_cast<float>(ticks);
                    }
                    return table;
                }();

                if (n_blocks <= static_cast<int>(std::size(fall)) - 1)
                {
                    return fall[n_blocks];
                }
                // fallback to terminal velocity beyond the table
                return fall.back() + static_cast<float>(n_blocks - static_cast<int>(std::size(fall)) + 1) / (0.08f * 0.98f / (1.0f - 0.98f));
            }

            float TickHeuristic(const int dx, const int dy, const int dz)
            {
                // Approximation of move up/falling down, not strictly correct; trading a bit of optimality for a lot of speed
                return TickCost::walk * (std::abs(dx) + std::abs(dz)) + (dy > 0 ? TickCost::jump_up - TickCost::walk + TickCost::jump_penalty : -TickCost::FallTicks(2) / 2.0f) * dy;
            }
        }

        Landing StandIn(BlockCache& cache, const Position& pos)
        {
            const PathfindingBlockstate& block = cache.Get(pos);
            const PathfindingBlockstate& below = cache.Get(pos + Position(0, -1, 0));
            if (block.IsClimbable() && below.GetHeight() + 1e-3f < pos.y)
            {
                return { pos, pos.y + 0.5f };
            }
            return { pos, std::max(block.GetHeight(), below.GetHeight()) };
        }

        Landing LandOn(BlockCache& cache, const Position& pos)
        {
            return StandIn(cache, cache.Get(pos).GetHeight() + 1e-3f > pos.y + 1.0f ? pos + Position(0, 1, 0) : pos);
        }

        // surface of the top of the water block
        constexpr float water_surface_height = 8.0f / 9.0f;
        int DiveDepth(const int n_blocks)
        {
            double y = n_blocks;
            double v_y = 0.0;
            double lowest = y;
            while (true)
            {
                const bool in_fluid = y < water_surface_height;
                if (in_fluid)
                {
                    // simulate jump during Move
                    v_y += 0.04;
                }
                y += v_y;
                lowest = std::min(lowest, y);

                // Simulate sinking physics
                if (!in_fluid)
                {
                    v_y = (v_y - 0.08) * 0.98;
                }
                else
                {
                    v_y = v_y * 0.8 - 0.005;
                    if (v_y >= 0.0)
                    {
                        break;
                    }
                }
            }
            return lowest < 0.0 ? static_cast<int>(std::ceil(-lowest)) : 0;
        }

        std::optional<Landing> Fall(BlockCache& cache, const Position& start, int fall_y, const int min_y, const bool take_damage)
        {
            for (Position p = start; p.y >= min_y; --p.y)
            {
                const PathfindingBlockstate& block = cache.Get(p);
                if (block.IsEmpty())
                {
                    continue;
                }

                if (block.IsHazardous() ||
                    (take_damage && p.y < fall_y - 3 &&
                        // Not safe to land in a waterlogged block if its top face is higher than the water surface
                        !(block.IsClimbable() || (block.GetBlockstate()->IsWaterlogged() && block.GetHeight() - p.y < water_surface_height))
                    )
                )
                {
                    return std::nullopt;
                }
                if (!block.IsFluid())
                {
                    return LandOn(cache, p);
                }
                // Dive through the fluid blocks
                for (int depth = DiveDepth(fall_y - p.y); depth > 0 && cache.Get(p + Position(0, -1, 0)).IsFluid(); --depth)
                {
                    --p.y;
                }

                if (cache.Get(p + Position(0, -1, 0)).IsFluid())
                {
                    return StandIn(cache, p);
                }

                // Water resets the fall damage
                fall_y = p.y;
            }
            return std::nullopt;
        }


        bool IsCentred(const LocalPlayer& player, const Vector3<double>& pos, const Vector3<double>& target)
        {
            const double half_player_width = 0.5 * player.GetWidth();
            const double dx = pos.x - target.x;
            const double dz = pos.z - target.z;
            return dx * dx + dz * dz < (0.5 - half_player_width) * (0.5 - half_player_width);
        }

        void AdjustCentre(LocalPlayer& player, const Vector3<double>& pos, const Vector3<double>& target)
        {
            if (!IsCentred(player, pos, target))
            {
                player.LookAt(target, false);
                player.SetInputsForward(1.0f);
            }
        }

        bool HoverJump(const LocalPlayer& player, const Vector3<double>& pos, const double target_y)
        {
            if (player.GetOnGround() && !player.IsInFluid() && !player.IsClimbing())
            {
                return false;
            }
            // Go up and down around the middle of the block
            return pos.y < target_y - 0.1 || (player.GetSpeedY() > 0.0 && pos.y < target_y + 0.1);
        }

        bool IsFloating(const World& world, const PathStep& step)
        {
            const Blockstate* block = world.GetBlock(step.block);
            return step.feet_y > step.block.y && block != nullptr &&
                (block->IsClimbable() || (block->IsFluidOrWaterlogged() && !block->IsSolid()));
        }


        bool MoveWalk(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step, const bool sprint)
        {
            const Vector3<double> target(step.block.x + 0.5, step.feet_y, step.block.z + 0.5);
            const Vector3<double> look_at_target = target + Vector3<double>(0.0, local_player->GetEyeHeight(), 0.0);
            const Vector3<double> start_offset = target - local_player->GetPosition();
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
            const bool floating = IsFloating(*client.GetWorld(), step);

            local_player->LookAt(look_at_target, true);

            // Move forward until the player is in the target column
            return Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                const Vector3<double> to_target = target - pos;
                if (to_target.x * start_offset.x + to_target.z * start_offset.z < 0.0 || IsCentred(*local_player, pos, target))
                {
                    return true;
                }
                local_player->LookAt(look_at_target, false);
                local_player->SetInputsForward(1.0f);
                local_player->SetInputsSprint(sprint);
                // Stay around the centre of the fluid/climbable on the way
                if (floating && HoverJump(*local_player, pos, target.y))
                {
                    local_player->SetInputsJump(true);
                }
                return false;
            }, client, (std::abs(start_offset.x) + std::abs(start_offset.z) + std::max(0.0, start_offset.y)) * 20.0 * ms_per_tick);
        }

        bool MoveJump(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step, const bool sprint)
        {
            const Vector3<double> target(step.block.x + 0.5, step.feet_y, step.block.z + 0.5);
            const int target_block_y = static_cast<int>(std::floor(step.feet_y));
            const Vector3<double> look_at_target = target + Vector3<double>(0.0, local_player->GetEyeHeight(), 0.0);
            const Vector3<double> start_offset = target - local_player->GetPosition();
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
            const bool floating = IsFloating(*client.GetWorld(), step);

            local_player->LookAt(look_at_target, true);

            // Wait for the feet to be above the target block before moving forward
            if (!Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                // Checked before setting the input, so moving forward can start on this tick
                if (local_player->GetY() >= target_block_y)
                {
                    return true;
                }
                local_player->SetInputsJump(true);
                return false;
            }, client, 15.0 * ms_per_tick))
            {
                return false;
            }

            // Move forward until the player is in the target column
            return Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                const Vector3<double> to_target = target - pos;
                if (to_target.x * start_offset.x + to_target.z * start_offset.z < 0.0 || IsCentred(*local_player, pos, target))
                {
                    return true;
                }
                local_player->LookAt(look_at_target, false);
                local_player->SetInputsForward(1.0f);
                local_player->SetInputsSprint(sprint);
                // Stay around the centre of the fluid/climbable on the way
                if (floating && HoverJump(*local_player, pos, target.y))
                {
                    local_player->SetInputsJump(true);
                }
                return false;
            }, client, (std::abs(start_offset.x) + std::abs(start_offset.z) + std::max(0.0, start_offset.y)) * 20.0 * ms_per_tick);
        }

        bool MoveGapJump(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step, const bool sprint)
        {
            const Vector3<double> target(step.block.x + 0.5, step.feet_y, step.block.z + 0.5);
            const int target_block_y = static_cast<int>(std::floor(step.feet_y));
            const Vector3<double> look_at_target = target + Vector3<double>(0.0, local_player->GetEyeHeight(), 0.0);
            const Vector3<double> start_offset = target - local_player->GetPosition();
            const bool going_down = start_offset.y < -0.25;
            const bool long_fall = start_offset.y < -2.5;
            const double half_player_width = 0.5 * local_player->GetWidth();
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
            std::shared_ptr<World> world = client.GetWorld();
            const bool floating = IsFloating(*world, step);
            bool braking = false;

            // Jump to brake when falling fast in the target fluid, or to stay around its centre
            const auto float_jump = [&](const Vector3<double>& pos) {
                const Blockstate* feet_block = world->GetBlock(pos.ToBlockPos());
                const bool feet_in_fluid = feet_block != nullptr && !feet_block->IsSolid() && feet_block->IsFluidOrWaterlogged();
                braking = braking || (feet_in_fluid && local_player->GetSpeedY() < -0.35);
                return braking || HoverJump(*local_player, pos, target.y);
            };

            local_player->LookAt(look_at_target, true);

            // Move forward to get some speed before jumping
            const Vector3<double> start(std::floor(local_player->GetX()) + 0.5, 0.0, std::floor(local_player->GetZ()) + 0.5);
            if (!Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                local_player->LookAt(look_at_target, false);
                local_player->SetInputsForward(1.0f);
                local_player->SetInputsSprint(sprint);

                if (local_player->GetOnGround() &&
                    Vector3<double>(local_player->GetX(), 0.0, local_player->GetZ()).SqrDist(start) > half_player_width * half_player_width)
                {
                    local_player->SetInputsJump(true);
                    return true;
                }
                return false;
            }, client, 20.0 * ms_per_tick))
            {
                return false;
            }

            // Move forward until the player is in the target column
            // Go backward to make sure we don't overshoot
            if (!Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                const Vector3<double> to_target = target - pos;
                if (to_target.x * start_offset.x + to_target.z * start_offset.z < 0.0 || IsCentred(*local_player, pos, target))
                {
                    return true;
                }
                float forward = 1.0f;
                if (going_down && static_cast<int>(std::floor(pos.x)) == step.block.x && static_cast<int>(std::floor(pos.z)) == step.block.z)
                {
                    const Vector3<double> speed = local_player->GetSpeed();
                    const double horizontal_speed = std::max(std::abs(speed.x), std::abs(speed.z));
                    if (horizontal_speed > 0.12)
                    {
                        forward = -1.0f;
                    }
                    else if (horizontal_speed > 0.06)
                    {
                        forward = 0.0f;
                    }
                }
                local_player->LookAt(look_at_target, false);
                local_player->SetInputsForward(forward);
                local_player->SetInputsSprint(sprint && forward == 1.0f);
                // Brake or stay in the fluid/climbable on the way
                if (floating && float_jump(pos))
                {
                    local_player->SetInputsJump(true);
                }
                return false;
            }, client, (std::abs(start_offset.x) + std::abs(start_offset.z) + going_down + std::max(0.0, start_offset.y)) * 20.0 * ms_per_tick))
            {
                return false;
            }

            // Wait for the landing, or the end of the drop in a fluid
            if (!Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                if (braking ?
                    local_player->GetSpeedY() >= 0.0 :
                    std::floor(pos.y) <= target_block_y && (local_player->GetOnGround() || local_player->IsClimbing() || local_player->IsInFluid())
                )
                {
                    return true;
                }
                const Blockstate* feet_block = world->GetBlock(pos.ToBlockPos());
                const bool jump = floating && float_jump(pos);
                // Sneak to go down in a fluid/scaffolding
                local_player->SetInputsSneak(
                    !jump && feet_block != nullptr &&
                    (
                        feet_block->IsFluidOrWaterlogged() ||
                        feet_block->IsScaffolding() ||
                        (feet_block->IsAir() && long_fall)
                    )
                );
                local_player->SetInputsJump(jump);
                AdjustCentre(*local_player, pos, target);
                return false;
            }, client, 20.0 * (1.0 + std::abs(start_offset.y)) * ms_per_tick))
            {
                return false;
            }

            // Went deeper than the target block, swim back up
            return Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                if (std::floor(pos.y) >= target_block_y)
                {
                    return true;
                }
                local_player->SetInputsJump(true);
                AdjustCentre(*local_player, pos, target);
                return false;
            }, client, 20.0 * (1.0 + std::abs(start_offset.y)) * ms_per_tick);
        }

        bool MoveDrop(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step, const bool sprint)
        {
            const Vector3<double> target(step.block.x + 0.5, step.feet_y, step.block.z + 0.5);
            const int target_block_y = static_cast<int>(std::floor(step.feet_y));
            const Vector3<double> look_at_target = target + Vector3<double>(0.0, local_player->GetEyeHeight(), 0.0);
            const Vector3<double> start_offset = target - local_player->GetPosition();
            const bool long_fall = start_offset.y < -2.5;
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
            std::shared_ptr<World> world = client.GetWorld();
            const bool floating = IsFloating(*world, step);
            bool braking = false;

            // Jump to brake when falling fast in the target fluid, or to stay around its centre
            const auto float_jump = [&](const Vector3<double>& pos) {
                const Blockstate* feet_block = world->GetBlock(pos.ToBlockPos());
                const bool feet_in_fluid = feet_block != nullptr && !feet_block->IsSolid() && feet_block->IsFluidOrWaterlogged();
                braking = braking || (feet_in_fluid && local_player->GetSpeedY() < -0.35);
                return braking || HoverJump(*local_player, pos, target.y);
            };

            local_player->LookAt(look_at_target, true);

            // Walk until the player is in the target column (already in it when falling out of a climbable)
            // Go backward to slow down once above the target column to make sure we don't overshoot
            if ((std::abs(start_offset.x) > 0.5 || std::abs(start_offset.z) > 0.5) && !Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                const Vector3<double> to_target = target - pos;
                if (to_target.x * start_offset.x + to_target.z * start_offset.z < 0.0 || IsCentred(*local_player, pos, target))
                {
                    return true;
                }
                float forward = 1.0f;
                if (static_cast<int>(std::floor(pos.x)) == step.block.x && static_cast<int>(std::floor(pos.z)) == step.block.z)
                {
                    const Vector3<double> speed = local_player->GetSpeed();
                    const double horizontal_speed = std::max(std::abs(speed.x), std::abs(speed.z));
                    if (horizontal_speed > 0.12)
                    {
                        forward = -1.0f;
                    }
                    else if (horizontal_speed > 0.06)
                    {
                        forward = 0.0f;
                    }
                }
                local_player->LookAt(look_at_target, false);
                local_player->SetInputsForward(forward);
                local_player->SetInputsSprint(sprint && forward == 1.0f);
                // Brake or stay in the fluid/climbable on the way
                if (floating && float_jump(pos))
                {
                    local_player->SetInputsJump(true);
                }
                return false;
            }, client, (std::abs(start_offset.x) + std::abs(start_offset.z) + 1.0 + std::max(0.0, start_offset.y)) * 20.0 * ms_per_tick))
            {
                return false;
            }

            // Wait for the landing, or the end of the drop in a fluid
            if (!Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                if (braking ?
                    local_player->GetSpeedY() >= 0.0 :
                    std::floor(pos.y) <= target_block_y && (local_player->GetOnGround() || local_player->IsClimbing() || local_player->IsInFluid())
                )
                {
                    return true;
                }
                const Blockstate* feet_block = world->GetBlock(pos.ToBlockPos());
                const bool jump = floating && float_jump(pos);
                // Sneak to go down in a fluid/scaffolding
                local_player->SetInputsSneak(
                    !jump && feet_block != nullptr &&
                    (
                        feet_block->IsFluidOrWaterlogged() ||
                        feet_block->IsScaffolding() ||
                        (feet_block->IsAir() && long_fall)
                    )
                );
                local_player->SetInputsJump(jump);
                AdjustCentre(*local_player, pos, target);
                return false;
            }, client, 20.0 * (1.0 + std::abs(start_offset.y)) * ms_per_tick))
            {
                return false;
            }

            // Went deeper than the target block, swim back up
            return Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                if (std::floor(pos.y) >= target_block_y)
                {
                    return true;
                }
                local_player->SetInputsJump(true);
                AdjustCentre(*local_player, pos, target);
                return false;
            }, client, 20.0 * (1.0 + std::abs(start_offset.y)) * ms_per_tick);
        }

        bool MoveClimbUp(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step)
        {
            const Vector3<double> target(step.block.x + 0.5, step.feet_y, step.block.z + 0.5);
            const int target_block_y = static_cast<int>(std::floor(step.feet_y));
            const Vector3<double> look_at_target = target + Vector3<double>(0.0, local_player->GetEyeHeight(), 0.0);
            const Vector3<double> start_offset = target - local_player->GetPosition();
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();

            local_player->LookAt(look_at_target, true);

            // Jump to go up until the feet are in the target block
            return Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                if (std::floor(pos.y) >= target_block_y)
                {
                    return true;
                }
                local_player->SetInputsJump(true);
                AdjustCentre(*local_player, pos, target);
                return false;
            }, client, 20.0 * (1.0 + std::abs(start_offset.y)) * ms_per_tick);
        }

        bool MoveClimbDown(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step)
        {
            const Vector3<double> target(step.block.x + 0.5, step.feet_y, step.block.z + 0.5);
            const int target_block_y = static_cast<int>(std::floor(step.feet_y));
            const Vector3<double> look_at_target = target + Vector3<double>(0.0, local_player->GetEyeHeight(), 0.0);
            const Vector3<double> start_offset = target - local_player->GetPosition();
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();
            std::shared_ptr<World> world = client.GetWorld();

            local_player->LookAt(look_at_target, true);

            // Go down until the feet are in the target block
            return Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                if (std::floor(pos.y) <= target_block_y && (local_player->GetOnGround() || local_player->IsClimbing() || local_player->IsInFluid()))
                {
                    return true;
                }
                // Sneak to go down in a fluid/scaffolding
                const Blockstate* feet_block = world->GetBlock(pos.ToBlockPos());
                local_player->SetInputsSneak(feet_block != nullptr && (feet_block->IsFluidOrWaterlogged() || feet_block->IsScaffolding()));
                AdjustCentre(*local_player, pos, target);
                return false;
            }, client, 20.0 * (1.0 + std::abs(start_offset.y)) * ms_per_tick);
        }

        bool MoveClimbOut(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step, const bool sprint)
        {
            const Vector3<double> target(step.block.x + 0.5, step.feet_y, step.block.z + 0.5);
            const Vector3<double> look_at_target = target + Vector3<double>(0.0, local_player->GetEyeHeight(), 0.0);
            const Vector3<double> start_offset = target - local_player->GetPosition();
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();

            local_player->LookAt(look_at_target, true);

            // Walk until the player is in the target column, jumping to climb out of the fluid/climbable
            return Utilities::YieldForCondition([&]() {
                if (local_player->GetDirtyInputs())
                {
                    return false;
                }
                const Vector3<double> pos = local_player->GetPosition();
                const Vector3<double> to_target = target - pos;
                if (to_target.x * start_offset.x + to_target.z * start_offset.z < 0.0 || IsCentred(*local_player, pos, target))
                {
                    return true;
                }
                local_player->LookAt(look_at_target, false);
                local_player->SetInputsForward(1.0f);
                local_player->SetInputsSprint(sprint);
                if (HoverJump(*local_player, pos, target.y))
                {
                    local_player->SetInputsJump(true);
                }
                return false;
            }, client, (std::abs(start_offset.x) + std::abs(start_offset.z) + std::max(0.0, start_offset.y)) * 20.0 * ms_per_tick);
        }

        bool Move(BehaviourClient& client, std::shared_ptr<LocalPlayer>& local_player, const PathStep& step, const bool sprint)
        {
            switch (step.movement_type)
            {
            case MovementType::Walk:
                return MoveWalk(client, local_player, step, sprint);
            case MovementType::JumpMove:
                return MoveJump(client, local_player, step, sprint);
            case MovementType::GapJump:
                return MoveGapJump(client, local_player, step, sprint);
            case MovementType::Drop:
                return MoveDrop(client, local_player, step, sprint);
            case MovementType::ClimbUp:
                return MoveClimbUp(client, local_player, step);
            case MovementType::ClimbDown:
                return MoveClimbDown(client, local_player, step);
            case MovementType::ClimbOut:
                return MoveClimbOut(client, local_player, step, sprint);
            }
            return false;
        }

        void AdjustPosSpeed(BehaviourClient& client, const Vector3<double>& target)
        {
            std::shared_ptr<LocalPlayer> player = client.GetLocalPlayer();
            const Vector3<double> pos = player->GetPosition();
            const double ms_per_tick = client.GetPhysicsManager()->GetMsPerTick();

            Utilities::YieldForCondition([&]() -> bool {
                if (player->GetDirtyInputs())
                {
                    return false;
                }

                const Vector3<double> pos = player->GetPosition();
                const Vector3<double> speed = player->GetSpeed();
                if (std::abs(pos.x - target.x) < 0.2 &&
                    std::abs(pos.z - target.z) < 0.2 &&
                    std::abs(speed.x) < 0.05 &&
                    std::abs(speed.z) < 0.05)
                {
                    return true;
                }

                const float yaw_rad = player->GetYaw() * 0.01745329251994 /* PI/180 */;
                const double cos_yaw = std::cos(yaw_rad);
                const double sin_yaw = std::sin(yaw_rad);

                // Project on forward/left axis
                const double delta_forward = (target.z - pos.z) * cos_yaw - (target.x - pos.x) * sin_yaw;
                const double delta_left = (target.x - pos.x) * cos_yaw + (target.z - pos.z) * sin_yaw;
                const double speed_forward = speed.z * cos_yaw - speed.x * sin_yaw;
                const double speed_left = speed.x * cos_yaw + speed.z * sin_yaw;

                // If going too fast, reduce speed
                if (std::abs(speed_forward) > 0.1)
                {
                    player->SetInputsForward(speed_forward > 0.0 ? -1.0f : 1.0f);
                }
                // Opposite signs or going toward the same direction but slowly
                else if (delta_forward * speed_forward < 0.0 || std::abs(speed_forward) < 0.02)
                {
                    player->SetInputsForward(delta_forward > 0.0 ? 1.0f : -1.0f);
                }
                else
                {
                    player->SetInputsForward(0.0f);
                }

                // Same thing on left axis
                if (std::abs(speed_left) > 0.1)
                {
                    player->SetInputsLeft(speed_left > 0.0 ? -1.0f : 1.0f);
                }
                else if (delta_left * speed_left < 0.0 || std::abs(speed_left) < 0.02)
                {
                    player->SetInputsLeft(delta_left > 0.0 ? 1.0f : -1.0f);
                }
                else
                {
                    player->SetInputsLeft(0.0f);
                }

                return false;
            }, client, 20.0 * ms_per_tick);
        }
    }
}
