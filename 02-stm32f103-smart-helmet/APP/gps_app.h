#ifndef __GPS_APP_H__
#define __GPS_APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  int32_t latitude_x1e7;
  int32_t longitude_x1e7;
  uint8_t fix_valid;
  uint8_t satellites;
  uint8_t valid;
  uint32_t last_update_ms;
} gps_app_data_t;

void gps_app_init(void);
void gps_app_task(void);
uint8_t gps_app_get_snapshot(gps_app_data_t *out);

#ifdef __cplusplus
}
#endif

#endif
