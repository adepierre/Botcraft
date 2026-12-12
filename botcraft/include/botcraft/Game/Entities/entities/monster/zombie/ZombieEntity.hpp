#pragma once

#include "botcraft/Game/Entities/entities/monster/MonsterEntity.hpp"

namespace Botcraft
{
    class ZombieEntity : public MonsterEntity
    {
    private:
        static constexpr std::array metadata_names{
            std::string_view("data_baby_id"),
            std::string_view("data_special_type_id"),
#if PROTOCOL_VERSION < 405 /* < 1.14 */
            std::string_view("data_are_hands_up"),
#endif
#if PROTOCOL_VERSION > 340 /* > 1.12.2 */
            std::string_view("data_drowned_conversion_id"),
#endif
#if PROTOCOL_VERSION > 777 /* > 26.3 */
            std::string_view("data_frostbite_conversion_id"),
#endif
        };
    protected:
        static constexpr int metadata_count = static_cast<int>(metadata_names.size());
        static constexpr int hierarchy_metadata_count = MonsterEntity::metadata_count + MonsterEntity::hierarchy_metadata_count;

    public:
        ZombieEntity();
        virtual ~ZombieEntity();

        // Object related stuff
        virtual std::string GetName() const override;
        virtual EntityType GetType() const override;

        // Static stuff, for easier comparison
        static std::string GetClassName();
        static EntityType GetClassType();


        virtual ProtocolCraft::Json::Value Serialize() const override;

        // Metadata stuff
        bool GetDataBabyId() const;
        int GetDataSpecialTypeId() const;
#if PROTOCOL_VERSION < 405 /* < 1.14 */
        bool GetDataAreHandsUp() const;
#endif
#if PROTOCOL_VERSION > 340 /* > 1.12.2 */
        bool GetDataDrownedConversionId() const;
#endif
#if PROTOCOL_VERSION > 777 /* > 26.3 */
        bool GetDataFrostbiteConversionId() const;
#endif

        void SetDataBabyId(const bool data_baby_id);
        void SetDataSpecialTypeId(const int data_special_type_id);
#if PROTOCOL_VERSION < 405 /* < 1.14 */
        void SetDataAreHandsUp(const bool data_are_hands_up);
#endif
#if PROTOCOL_VERSION > 340 /* > 1.12.2 */
        void SetDataDrownedConversionId(const bool data_drowned_conversion_id);
#endif
#if PROTOCOL_VERSION > 777 /* > 26.3 */
        void SetDataFrostbiteConversionId(const bool data_frostbite_conversion_id);
#endif

        // Attribute stuff
        double GetAttributeSpawnReinforcementsChanceValue() const;

#if PROTOCOL_VERSION < 767 /* < 1.21 */
        // b9766b59-9566-4402-bc1f-2ee2a276d836
        static constexpr std::array<unsigned char, 16> speed_modifier_baby_key = { 0xB9, 0x76, 0x6B, 0x59, 0x95, 0x66, 0x44, 0x2, 0xBC, 0x1F, 0x2E, 0xE2, 0xA2, 0x76, 0xD8, 0x36 };
#else
        inline static const std::string speed_modifier_baby_key = "minecraft:baby";
        inline static const std::string reinforcement_caller_charge_key = "minecraft:reinforcement_caller_charge";
        inline static const std::string zombie_reinforcement_callee_charge_key = "minecraft:reinforcement_callee_charge";
        inline static const std::string leader_zombie_bonus_key = "minecraft:leader_zombie_bonus";
        inline static const std::string zombie_random_spawn_bonus_key = "minecraft:zombie_random_spawn_bonus";
#endif


    protected:
        virtual double GetWidthImpl() const override;
        virtual double GetHeightImpl() const override;

    };
}
