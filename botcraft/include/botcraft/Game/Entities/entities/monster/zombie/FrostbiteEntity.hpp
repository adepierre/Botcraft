#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "botcraft/Game/Entities/entities/monster/zombie/RangedZombieEntity.hpp"

namespace Botcraft
{
    class FrostbiteEntity : public RangedZombieEntity
    {
    protected:
        static constexpr int metadata_count = 0;
        static constexpr int hierarchy_metadata_count = RangedZombieEntity::metadata_count + RangedZombieEntity::hierarchy_metadata_count;

    public:
        FrostbiteEntity();
        virtual ~FrostbiteEntity();

        // Object related stuff
        virtual std::string GetName() const override;
        virtual EntityType GetType() const override;

        // Static stuff, for easier comparison
        static std::string GetClassName();
        static EntityType GetClassType();


    protected:
        virtual double GetWidthImpl() const override;
        virtual double GetHeightImpl() const override;

    };
}
#endif
