#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include "botcraft/Game/Entities/entities/monster/zombie/RangedZombieEntity.hpp"

namespace Botcraft
{
    RangedZombieEntity::RangedZombieEntity()
    {

    }

    RangedZombieEntity::~RangedZombieEntity()
    {

    }


    bool RangedZombieEntity::IsRangedZombie() const
    {
        return true;
    }
}
#endif
