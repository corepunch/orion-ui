#include <math.h>

#include <platform/platform.h>
#include <mapview/map.h>
#include <editor/editor.h>
#include <editor/resident.h>

extern bool running;
extern bool mode;

void handle_scroll(int wheel[], map_data_t *map) {
  extern int pixel;
  int move_x = wheel[0], move_y = wheel[1];
//  static int buffer_x = 0;
//  static int buffer_y = 0;
//  buffer_x += wheel[0];
//  buffer_y += wheel[1];
//  
//  // Reset buffer_y if scroll direction changed
//  if ((buffer_y ^ wheel[1]) < 0) {
//    buffer_y = wheel[1];
//  }
//  if ((buffer_x ^ wheel[0]) < 0) {
//    buffer_x = wheel[0];
//  }
//  
//  int move_x, move_y;
//  
//  // Correct rounding for both positive and negative
//  if (buffer_y >= 0) {
//    move_y = (buffer_y & ~7); // positive side: floor down
//  } else {
//    move_y = -((-buffer_y) & ~7); // negative side: floor up
//  }
//  
//  // Correct rounding for both positive and negative
//  if (buffer_x >= 0) {
//    move_x = (buffer_x & ~7); // positive side: floor down
//  } else {
//    move_x = -((-buffer_x) & ~7); // negative side: floor up
//  }
  
  uint16_t index = pixel&~PIXEL_MASK;
//  if (move_y != 0) {
//    buffer_y -= move_y;
    switch (pixel&PIXEL_MASK) {
      case PIXEL_FLOOR:
        if (index < map->num_sectors) {
          map->sectors[index].floorheight -= move_y;
        }
        break;
      case PIXEL_CEILING:
        if (index < map->num_sectors) {
          map->sectors[index].ceilingheight -= move_y;
        }
        break;
      case PIXEL_MID:
      case PIXEL_TOP:
      case PIXEL_BOTTOM:
        if (index < map->num_sidedefs) {
          map->sidedefs[index].rowoffset -= move_y;
        }
        break;
      default:
        break;
    }
    
//    build_wall_vertex_buffer(map);
//    build_floor_vertex_buffer(map);
//  }
//  
//  if (move_x != 0) {
//    buffer_x -= move_x;
    switch (pixel&PIXEL_MASK) {
      case PIXEL_MID:
      case PIXEL_TOP:
      case PIXEL_BOTTOM:
        if (index < map->num_sidedefs) {
          map->sidedefs[pixel&~PIXEL_MASK].textureoffset += move_x;
        }
        break;
      default:
        break;
    }
    
    build_wall_vertex_buffer(map);
    build_floor_vertex_buffer(map);
//  }
}

void game_tick(game_t *game) {
  uint32_t current_time = (uint32_t)axGetMilliseconds();
  uint32_t elapsed_ms = current_time - game->last_time;
#ifdef DOOM_ED_LUA
  advance_world_time(game, elapsed_ms);
#endif
  float delta_time = MIN(elapsed_ms / 1000.0f, 0.1f);
  game->last_time = current_time;

  player_t *player = &game->player;
  // Apply mouse rotation if relative mode is enabled
  if (true) {
    // Horizontal mouse movement controls yaw (left/right rotation)
    player->angle += player->mouse_x_rel * sensitivity_x;
    
    // Keep angle within 0-360 range
    if (player->angle < 0) player->angle += 360;
    if (player->angle >= 360) player->angle -= 360;
    
    // Vertical mouse movement controls pitch (up/down looking)
    player->pitch -= player->mouse_y_rel * sensitivity_y;
    
    // Clamp pitch to prevent flipping over
    if (player->pitch > 89.0f) player->pitch = 89.0f;
    if (player->pitch < -89.0f) player->pitch = -89.0f;
  }
  
  // Convert player angle to radians for movement calculations
  float angle_rad = player->angle * M_PI / 180.0;
  
//  // Calculate forward/backward direction vector
//  float forward_x = -forward_move * cos(angle_rad) * MOVEMENT_SPEED; // Negative because DOOM's coordinate system
//  float forward_y = forward_move * sin(angle_rad) * MOVEMENT_SPEED;
//  float strafe_x = strafe_move * sin(angle_rad) * MOVEMENT_SPEED;
//  float strafe_y = strafe_move * cos(angle_rad) * MOVEMENT_SPEED;
//  
//  // Combine movement vectors
//  float move_x = forward_x + strafe_x;
//  float move_y = forward_y + strafe_y;
//  
//  // If there's any movement, apply it with collision detection and sliding
//  if (move_x != 0.0f || move_y != 0.0f) {
////    update_player_position_with_sliding(map, player, move_x * delta_time, move_y * delta_time);
//    player->x += move_x * delta_time;
//    player->y += move_y * delta_time;
//  }

  float input_x = -player->forward_move * cos(angle_rad) + player->strafe_move * sin(angle_rad);
  float input_y =  player->forward_move * sin(angle_rad) + player->strafe_move * cos(angle_rad);
  
  // Normalize input direction
  float input_len = sqrtf(input_x * input_x + input_y * input_y);
  if (input_len > 0.0f) {
    input_x /= input_len;
    input_y /= input_len;
    
    // Accelerate
    player->vel_x += input_x * ACCELERATION * delta_time;
    player->vel_y += input_y * ACCELERATION * delta_time;
  } else {
    // Apply friction
    float speed = sqrtf(player->vel_x * player->vel_x + player->vel_y * player->vel_y);
    if (speed > 0.0f) {
      float decel = FRICTION * delta_time;
      float new_speed = fmaxf(0.0f, speed - decel);
      float scale = new_speed / speed;
      player->vel_x *= scale;
      player->vel_y *= scale;
    }
  }
  
  // Clamp velocity
  float speed = sqrtf(player->vel_x * player->vel_x + player->vel_y * player->vel_y);
  if (speed > MAX_SPEED) {
    float scale = MAX_SPEED / speed;
    player->vel_x *= scale;
    player->vel_y *= scale;
  }
  
  // Update position
  
  if (game->playing) {
    play_tick(game, delta_time, player->vel_x * delta_time, player->vel_y * delta_time);
  } else {
      player->x += player->vel_x * delta_time;
      player->y += player->vel_y * delta_time;
  }
}
