#ifndef DXX_ND2_STATE_H
#define DXX_ND2_STATE_H

#include <stddef.h>
#include <stdint.h>
#include "object.h"
#include "player.h"
#include "wall.h"
#include "switch.h"
#include "fuelcen.h"
#include "ai.h"
#include "morph.h"
#include "laser.h"

typedef struct nd2_state_buffer {
	unsigned char *data;
	size_t size;
	size_t capacity;
} nd2_state_buffer;

typedef struct nd2_state_reader {
	const unsigned char *data;
	size_t size;
	size_t offset;
} nd2_state_reader;

void nd2_state_buffer_init(nd2_state_buffer *buffer);
void nd2_state_buffer_free(nd2_state_buffer *buffer);

/* Serialize the currently loaded simulation state into canonical bytes. */
int nd2_state_encode_current(nd2_state_buffer *buffer, uint64_t tick);

/* Restore the state produced by nd2_state_encode_current. */
int nd2_state_decode_current(const void *data, size_t size, uint64_t *tick);

/* FNV-1a over canonical state bytes. */
uint64_t nd2_state_hash(const void *data, size_t size);

/* The same canonical encodings used by keyframes, for delta records.
 * When previous is non-NULL, only changed fields are serialized. */
int nd2_state_encode_object(nd2_state_buffer *buffer, const object *o, const object *previous);
int nd2_state_decode_object(const void *data, size_t size, object *o, const object *previous);
int nd2_state_encode_player(nd2_state_buffer *buffer, const player *p, const player *previous);
int nd2_state_decode_player(const void *data, size_t size, player *p, const player *previous);
int nd2_state_encode_wall(nd2_state_buffer *buffer, const wall *value);
int nd2_state_decode_wall(const void *data, size_t size, wall *value);
int nd2_state_encode_active_door(nd2_state_buffer *buffer, const active_door *value);
int nd2_state_decode_active_door(const void *data, size_t size, active_door *value);
int nd2_state_encode_trigger(nd2_state_buffer *buffer, const trigger *value);
int nd2_state_decode_trigger(const void *data, size_t size, trigger *value);
int nd2_state_encode_matcen(nd2_state_buffer *buffer, const matcen_info *value);
int nd2_state_decode_matcen(const void *data, size_t size, matcen_info *value);
int nd2_state_encode_fuelcen(nd2_state_buffer *buffer, const FuelCenter *value);
int nd2_state_decode_fuelcen(const void *data, size_t size, FuelCenter *value);
int nd2_state_encode_ai_local(nd2_state_buffer *buffer, const ai_local *value, const ai_local *previous);
int nd2_state_decode_ai_local(const void *data, size_t size, ai_local *value, const ai_local *previous);
int nd2_state_encode_morph(nd2_state_buffer *buffer, const morph_data *value);
int nd2_state_decode_morph(const void *data, size_t size, morph_data *value);
int nd2_state_encode_muzzle(nd2_state_buffer *buffer, int muzzle_queue_index, const muzzle_info *value, size_t count);
int nd2_state_decode_muzzle(const void *data, size_t size, int *muzzle_queue_index, muzzle_info *value, size_t count);

#endif
