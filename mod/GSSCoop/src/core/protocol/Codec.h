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
void write(ByteWriter& w, const TransformMsg& m);
void write(ByteWriter& w, const WorldBeginMsg& m);
void write(ByteWriter& w, const WorldChunkMsg& m);
void write(ByteWriter& w, const WorldAckMsg& m);
bool read(ByteReader& r, HelloMsg& m);
bool read(ByteReader& r, WelcomeMsg& m);
bool read(ByteReader& r, TransformMsg& m);
bool read(ByteReader& r, WorldBeginMsg& m);
bool read(ByteReader& r, WorldChunkMsg& m);
bool read(ByteReader& r, WorldAckMsg& m);

// CustomerCodec.cpp
void write(ByteWriter& w, const CustomerSpawnMsg& m);
void write(ByteWriter& w, const CustomerGoneMsg& m);
void write(ByteWriter& w, const AiTransformsMsg& m);
void write(ByteWriter& w, const CustomerAnimMsg& m);
void write(ByteWriter& w, const CustomerMontageMsg& m);
void write(ByteWriter& w, const CustomerTaskMsg& m);
void write(ByteWriter& w, const CheckoutBasketMsg& m);
void write(ByteWriter& w, const CheckoutResultMsg& m);
bool read(ByteReader& r, CustomerSpawnMsg& m);
bool read(ByteReader& r, CustomerGoneMsg& m);
bool read(ByteReader& r, AiTransformsMsg& m);
bool read(ByteReader& r, CustomerAnimMsg& m);
bool read(ByteReader& r, CustomerMontageMsg& m);
bool read(ByteReader& r, CustomerTaskMsg& m);
bool read(ByteReader& r, CheckoutBasketMsg& m);
bool read(ByteReader& r, CheckoutResultMsg& m);

} // namespace gsscoop::core
