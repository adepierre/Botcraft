#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "botcraft/Game/Entities/entities/monster/zombie/ZombieEntity.hpp"

namespace Botcraft
{
    class RangedZombieEntity : public ZombieEntity
    {
    protected:
        static constexpr int metadata_count = 0;
        static constexpr int hierarchy_metadata_count = ZombieEntity::metadata_count + ZombieEntity::hierarchy_metadata_count;

    public:
        RangedZombieEntity();
        virtual ~RangedZombieEntity();

        virtual bool IsRangedZombie() const override;
    };
}
#endif
