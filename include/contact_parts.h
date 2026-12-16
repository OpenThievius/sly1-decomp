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
    void (*collectContacts)(ContactPart* c);   // ColliderDescriptor::collectContacts (collectContacts)
    void (*releaseContacts)(ContactPart* c);   // ColliderDescriptor::releaseContacts (releaseContacts)
};

// A part of a body (Collider): its descriptor and its link in the body's parts.
struct ContactPart
{
    ContactPartVt* vt;
    u8 pad[0x2E4 - 4];
    ContactPart* next;      // Collider::partLink
};

// A row of the body's contact table (ContactRow): its contacts with one other body, and the
// mirror row's head, which it keeps up to date.
struct ContactNode
{
    BodyContact* head;
    ContactNode* next;
    BodyContact** mirrorHead; // ContactRow::link
    ContactBody* other;
};

// The body's contact table (BodyContactTable): its rows.
struct ContactNodeList
{
    ContactNode* head;
};

struct ContactBody
{
    u8 objectFields[0x2C8];
    u64 placedFlags;        // PlacedObject::flags
    u8 reservedAfterFlags[8];
    ContactPart* parts;     // Collider::parts' head
    u8 reservedAfterParts[0x138];
    ContactBody* next;      // Collider::updatedLink, in the world's updatedObjects
    u8 reservedAfterLink[104];
    ContactNodeList* contacts; // Collider::contacts
    u8 reservedAfterContacts[52];
    s32 stateBits;          // Collider::stateBits
    u8 reservedAfterStateBits[124];
    u64 colliderFlags;      // Collider::colliderFlags
};

typedef char check_ContactBody[sizeof(ContactBody) == 0x540 ? 1 : -1];
typedef char check_ContactNode[sizeof(ContactNode) == 0x10 ? 1 : -1];

#endif
