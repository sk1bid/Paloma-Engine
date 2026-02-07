//-------------------------------------------------------------------------------------------------------------------------------------------------------------
//
// Foundation/NSData.hpp
//
// Copyright 2020-2024 Apple Inc.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
//-------------------------------------------------------------------------------------------------------------------------------------------------------------

#pragma once

//-------------------------------------------------------------------------------------------------------------------------------------------------------------

#include "NSObject.hpp"
#include "NSTypes.hpp"

//-------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace NS
{

// Reading Options
_NS_OPTIONS(UInteger, DataReadingOptions) {
    DataReadingMappedIfSafe = 1UL << 0,
    DataReadingUncached     = 1UL << 1,
    DataReadingMappedAlways = 1UL << 3,
};

// Writing Options
_NS_OPTIONS(UInteger, DataWritingOptions) {
    DataWritingAtomic            = 1UL << 0,
    DataWritingWithoutOverwriting = 1UL << 1,
};

class Data : public Copying<Data>
{
public:
    // Factory methods
    static Data* alloc();
    static Data* data();
    static Data* dataWithBytes(const void* bytes, UInteger length);
    static Data* dataWithBytesNoCopy(void* bytes, UInteger length, bool freeWhenDone);
    static Data* dataWithContentsOfFile(const class String* path);
    static Data* dataWithContentsOfURL(const class URL* url);
    
    // Init methods
    Data* init();
    Data* init(const void* bytes, UInteger length);
    Data* init(const Data* data);
    
    // Properties
    const void* bytes() const;
    void*       mutableBytes() const;
    UInteger    length() const;
    
    // Methods
    void        getBytes(void* buffer, UInteger length) const;
    bool        isEqualToData(const Data* other) const;
    Data*       subdataWithRange(Range range) const;
    bool        writeToFile(const String* path, bool atomically) const;
    bool        writeToFile(const String* path, DataWritingOptions options, Error** error) const;
};

}

//-------------------------------------------------------------------------------------------------------------------------------------------------------------

_NS_INLINE NS::Data* NS::Data::alloc()
{
    return Object::alloc<Data>(_NS_PRIVATE_CLS(NSData));
}

_NS_INLINE NS::Data* NS::Data::data()
{
    return Object::sendMessage<Data*>(_NS_PRIVATE_CLS(NSData), _NS_PRIVATE_SEL(data));
}

_NS_INLINE NS::Data* NS::Data::dataWithBytes(const void* bytes, UInteger length)
{
    return Object::sendMessage<Data*>(_NS_PRIVATE_CLS(NSData), _NS_PRIVATE_SEL(dataWithBytes_length_), bytes, length);
}

_NS_INLINE NS::Data* NS::Data::dataWithBytesNoCopy(void* bytes, UInteger length, bool freeWhenDone)
{
    return Object::sendMessage<Data*>(_NS_PRIVATE_CLS(NSData), _NS_PRIVATE_SEL(dataWithBytesNoCopy_length_freeWhenDone_), bytes, length, freeWhenDone);
}

_NS_INLINE NS::Data* NS::Data::dataWithContentsOfFile(const String* path)
{
    return Object::sendMessage<Data*>(_NS_PRIVATE_CLS(NSData), _NS_PRIVATE_SEL(dataWithContentsOfFile_), path);
}

_NS_INLINE NS::Data* NS::Data::dataWithContentsOfURL(const URL* url)
{
    return Object::sendMessage<Data*>(_NS_PRIVATE_CLS(NSData), _NS_PRIVATE_SEL(dataWithContentsOfURL_), url);
}

_NS_INLINE NS::Data* NS::Data::init()
{
    return Object::sendMessage<Data*>(this, _NS_PRIVATE_SEL(init));
}

_NS_INLINE NS::Data* NS::Data::init(const void* bytes, UInteger length)
{
    return Object::sendMessage<Data*>(this, _NS_PRIVATE_SEL(initWithBytes_length_), bytes, length);
}

_NS_INLINE NS::Data* NS::Data::init(const Data* data)
{
    return Object::sendMessage<Data*>(this, _NS_PRIVATE_SEL(initWithData_), data);
}

_NS_INLINE const void* NS::Data::bytes() const
{
    return Object::sendMessage<const void*>(this, _NS_PRIVATE_SEL(bytes));
}

_NS_INLINE void* NS::Data::mutableBytes() const
{
    return Object::sendMessage<void*>(this, _NS_PRIVATE_SEL(mutableBytes));
}

_NS_INLINE NS::UInteger NS::Data::length() const
{
    return Object::sendMessage<UInteger>(this, _NS_PRIVATE_SEL(length));
}

_NS_INLINE void NS::Data::getBytes(void* buffer, UInteger length) const
{
    Object::sendMessage<void>(this, _NS_PRIVATE_SEL(getBytes_length_), buffer, length);
}

_NS_INLINE bool NS::Data::isEqualToData(const Data* other) const
{
    return Object::sendMessage<bool>(this, _NS_PRIVATE_SEL(isEqualToData_), other);
}

_NS_INLINE NS::Data* NS::Data::subdataWithRange(Range range) const
{
    return Object::sendMessage<Data*>(this, _NS_PRIVATE_SEL(subdataWithRange_), range);
}

_NS_INLINE bool NS::Data::writeToFile(const String* path, bool atomically) const
{
    return Object::sendMessage<bool>(this, _NS_PRIVATE_SEL(writeToFile_atomically_), path, atomically);
}

_NS_INLINE bool NS::Data::writeToFile(const String* path, DataWritingOptions options, Error** error) const
{
    return Object::sendMessage<bool>(this, _NS_PRIVATE_SEL(writeToFile_options_error_), path, options, error);
}

//-------------------------------------------------------------------------------------------------------------------------------------------------------------
