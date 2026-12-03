#pragma once
// One write and one read per message, after the type byte. read returns false for anything malformed.
// Messages with k_fields use the templates in Fields.h; the rest are written by hand below.
// Internal to core/protocol: encode() and decode() in Protocol.cpp are the public way in.
#include "Checks.h"
#include "Fields.h"
#include "Protocol.h"

namespace gsscoop::core
{

// SessionCodec.cpp
void write(ByteWriter& w, const HelloMsg& m);
void write(ByteWriter& w, const WelcomeMsg& m);
bool read(ByteReader& r, HelloMsg& m);
bool read(ByteReader& r, WelcomeMsg& m);

// CustomerCodec.cpp
void write(ByteWriter& w, const CustomerSpawnMsg& m);
void write(ByteWriter& w, const AiTransformsMsg& m);
void write(ByteWriter& w, const CheckoutBasketMsg& m);
bool read(ByteReader& r, CustomerSpawnMsg& m);
bool read(ByteReader& r, AiTransformsMsg& m);
bool read(ByteReader& r, CheckoutBasketMsg& m);

} // namespace gsscoop::core
