#pragma once

#include <stdint.h>

#include <ncore/foundation/random.h>
#include <ncore/structs/color.h>
#include <ncore/structs/vector.h>
#include <ncore/types/types.h>

struct Genes {
public:
    Genes()
    {
        energy_capacity = nc::Random::rand_int( 50, 100 );
        speed           = nc::Random::rand_float( 3.0f, 10.0f ); // Speed in Meters per second (e.g., 3.0m/s to 10.0m/s)
        size            = nc::Random::rand_float( 0.3f, 1.0f );  // Size in Meters (e.g., 0.3m to 1.0m diameter)
        membrane_color  = nc::Color(
            static_cast<uint8_t>( nc::Random::rand_int( 1, 255 ) ),
            static_cast<uint8_t>( nc::Random::rand_int( 1, 255 ) ),
            static_cast<uint8_t>( nc::Random::rand_int( 1, 255 ) ), 150
        );
        aggresiveness = nc::Random::rand_int( 1, 20 );
    }

    // Traits (Parameters) of the organisms
    float energy_capacity;
    float speed;
    float size;
    float aggresiveness;
    nc::Color membrane_color;

    NSTRUCT_V( Genes )
    NC_PROPS_BEGIN()
    ADD_PROPERTY( energy_capacity )
    ADD_PROPERTY( speed )
    ADD_PROPERTY( size )
    ADD_PROPERTY( aggresiveness )
    ADD_PROPERTY( membrane_color )
    NC_PROPS_END()

    bool mutate( const uint32_t p_mut_prob, const float mut_rate )
    {
        //! \todo Fix mutation probability calculations
        if (static_cast<uint32_t>( nc::Random::rand_int( 0, p_mut_prob * 2 ) ) < p_mut_prob) {
            energy_capacity += nc::Random::rand_int( -mut_rate, mut_rate );
            speed += nc::Random::rand_int( -mut_rate, mut_rate );
            size += nc::Random::rand_int( -mut_rate, mut_rate );
            aggresiveness += nc::Random::rand_int( -mut_rate, mut_rate );
            return true;
        }

        return false;
    }
};
