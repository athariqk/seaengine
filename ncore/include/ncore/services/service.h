// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: service.h

#pragma once

#include <ncore/foundation/errors.h>
#include <ncore/object/object_info.h>

namespace nc {

class ConfigFile;

/**
 * @brief IService is an abstraction of raw engine power as a set of
 * procedural APIs. An instance of it serves as a fundamental building
 * block of the engine, such that, if one instance of it does not exist,
 * then a higher level feature may become impossible to achieve.
 *
 * When creating a new IService, the line of thinking usually goes like:
 * if I can leverage one or more IServices to achieve what I need, then
 * I probably should just use them. If one or more IServices can't provide
 * what I need, then I may need to create a new one.
 *
 * This is very inspired by Godot's server class concept.
 *
 * I think it SHOULD not own state, instead our runtime
 * ECS layer shall be the driver.
 *
 * There is so much alot to unpack regarding architecture and design of this relating
 * to the whole engine. TODO: write more about this so i don't forget
 */
class NCAPI IService : public Object {
    NCLASS( IService, Object )

public:
    virtual Error init( const Ref<ConfigFile>& p_cfg_file ) = 0;
    virtual void shutdown()                                 = 0;
};

class NCAPI NullService : public IService {
    NCLASS( NullService, IService )

public:
    Error init( const Ref<ConfigFile>& p_cfg_file ) override
    {
        return Error::OK;
    }
    void shutdown() override {}
};

} // namespace nc
