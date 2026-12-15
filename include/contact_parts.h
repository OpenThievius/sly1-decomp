// SPDX-License-Identifier: CC0-1.0
// The views of a body (a Collider without a parent), its parts and its contact rows that the
// world's contact pass (UpdateWorldContacts, world_contacts.cpp) works through: only the fields
// it reads, at Collider's offsets (collider.h).
#ifndef CONTACT_PARTS_H
#define CONTACT_PARTS_H

#include "common.h"

struct BodyContact;
struct ContactBody;
struct ContactPart;

// A part's descriptor: the two contact slots the pass calls.
struct ContactPartVt
{
    u8 earlierSlots[0x10C];
    void (*collectContacts)(ContactPart* c);   // 0x10C: ColliderDescriptor::collectContacts (slot 63)
    void (*releaseContacts)(ContactPart* c);   // 0x110: ColliderDescriptor::releaseContacts (slot 64)
};

// A part of a body (Collider): its descriptor and its link in the body's parts.
struct ContactPart
{
    ContactPartVt* vt;
    u8 pad[0x2E4 - 4];
    ContactPart* next;      // 0x2E4: Collider::partLink
};

// A row of the body's contact table (ContactRow): its contacts with one other body, and the
// mirror row's head, which it keeps up to date.
struct ContactNode
{
    BodyContact* head;      // 0x00
    ContactNode* next;      // 0x04
    BodyContact** mirrorHead; // 0x08: ContactRow::link
    ContactBody* other;     // 0x0C
};

// The body's contact table (BodyContactTable): its rows.
struct ContactNodeList
{
    ContactNode* head;
};

struct ContactBody
{
    u8 objectFields[0x2C8];
    u64 placedFlags;        // 0x2C8: PlacedObject::flags
    u8 reservedAfterFlags[0x2D8 - 0x2D0];
    ContactPart* parts;     // 0x2D8: Collider::parts' head
    u8 reservedAfterParts[0x414 - 0x2DC];
    ContactBody* next;      // 0x414: Collider::updatedLink, in the world's updatedObjects
    u8 reservedAfterLink[0x480 - 0x418];
    ContactNodeList* contacts; // 0x480: Collider::contacts
    u8 reservedAfterContacts[0x4B8 - 0x484];
    s32 stateBits;          // 0x4B8: Collider::stateBits
    u8 reservedAfterStateBits[0x538 - 0x4BC];
    u64 colliderFlags;      // 0x538: Collider::colliderFlags
};

typedef char check_ContactBody[sizeof(ContactBody) == 0x540 ? 1 : -1];
typedef char check_ContactNode[sizeof(ContactNode) == 0x10 ? 1 : -1];

#endif
