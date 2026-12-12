#if PROTOCOL_VERSION > 777 /* > 26.3 */
#pragma once

#include "botcraft/Game/Entities/entities/projectile/throwableitemprojectile/ThrowableBallProjectileEntity.hpp"

namespace Botcraft
{
    class IceBallEntity : public ThrowableBallProjectileEntity
    {
    protected:
        static constexpr int metadata_count = 0;
        static constexpr int hierarchy_metadata_count = ThrowableBallProjectileEntity::metadata_count + ThrowableBallProjectileEntity::hierarchy_metadata_count;

    public:
        IceBallEntity();
        virtual ~IceBallEntity();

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
