#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stddef.h>
#include <stdint.h>

typedef struct
{
    uint8_t *buffer;
    size_t size;
    volatile size_t head;
    volatile size_t tail;
} RingBuffer_t;

static inline size_t RingBuffer_NextIndex(const RingBuffer_t *rb, size_t index)
{
    ++index;
    if(index >= rb->size)
    {
        index = 0U;
    }
    return index;
}

static inline void RingBuffer_Init(RingBuffer_t *rb, uint8_t *buffer, size_t size)
{
    if((rb == NULL) || (buffer == NULL) || (size < 2U))
    {
        return;
    }

    rb->buffer = buffer;
    rb->size = size;
    rb->head = 0U;
    rb->tail = 0U;
}

static inline size_t RingBuffer_Write(RingBuffer_t *rb, const uint8_t *data, size_t length)
{
    size_t written = 0U;

    if((rb == NULL) || (rb->buffer == NULL) || (data == NULL))
    {
        return 0U;
    }

    while(written < length)
    {
        size_t next = RingBuffer_NextIndex(rb, rb->head);

        if(next == rb->tail)
        {
            break;
        }

        rb->buffer[rb->head] = data[written];
        rb->head = next;
        ++written;
    }

    return written;
}

static inline size_t RingBuffer_Read(RingBuffer_t *rb, uint8_t *data, size_t length)
{
    size_t read = 0U;

    if((rb == NULL) || (rb->buffer == NULL) || (data == NULL))
    {
        return 0U;
    }

    while((read < length) && (rb->tail != rb->head))
    {
        data[read] = rb->buffer[rb->tail];
        rb->tail = RingBuffer_NextIndex(rb, rb->tail);
        ++read;
    }

    return read;
}

#endif
