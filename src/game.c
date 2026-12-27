#include <string.h>
#include "game.h"
#include <stdint.h>
#include "background.h"
#include "sprite.h"
#include "mosquito_sprites.h"
#include "audio.h"
#include "game_engine/ticket_service.h"


static int mosquito_anim_frame = 0;
static int mosquito_anim_timer = 0;

#define MOSQUITO_ANIM_SPEED 8

#define MOSQUITO_COUNT 6
#define MOSQUITO_SIZE  8

#define COLOR_BG       0x0841
#define COLOR_BORDER   0x0320
#define COLOR_MOSQUITO 0x07FF
#define COLOR_CAT      0xFFE0
#define COLOR_CAT_DARK 0xF800

#define COLOR_PANEL       0x3006
#define COLOR_PANEL_EDGE  0x600C
#define COLOR_PANEL_LIGHT 0x900F

#define COLOR_SCORE       0xFFFF

#define COLOR_DEFENSE  0x07E0  // Зелёный
#define COLOR_ATTACK   0xF800  // Красный

#define CAT_X 125
#define CAT_Y 120

#define CAT_W 90
#define CAT_H 95


#define GAME_FPS 60
#define DEFAULT_GAME_DURATION_SECONDS 240u
static uint32_t game_duration_seconds = DEFAULT_GAME_DURATION_SECONDS;
static uint32_t ticket_divider = 5u;

#define INITIAL_ATTACKERS 2
#define MAX_ATTACKERS 6
#define DIFFICULTY_INTERVAL (40 * GAME_FPS)


#define CAT_STATE_IDLE      0
#define CAT_STATE_BITTEN    1
#define CAT_STATE_ESCAPE    2

static int cat_state = CAT_STATE_IDLE;
static int cat_frame = 0;
static int cat_anim_timer = 0;

#define CAT_ANIM_SPEED 110


typedef struct
{
    float x;
    float y;
    float speed;

    float vx;
    float vy;

    int attacking;
    int attack_timer;
    int flight_timer;
} Mosquito;


static Mosquito mosquitoes[MOSQUITO_COUNT];

static int kills;
static int attacks;

static uint32_t frame_count;
static uint32_t random_seed;

static int max_attackers;
static int game_over;
static int result_score;

static bool demo_mode = true;
static uint32_t demo_frame_count;
static int mouse_cursor_x = GAME_WIDTH / 2;
static int mouse_cursor_y = GAME_HEIGHT / 2;
static bool mouse_cursor_visible;

static game_asset_row_reader_t asset_row_reader;

void game_set_asset_row_reader(game_asset_row_reader_t reader)
{
    asset_row_reader = reader;
}

void game_set_runtime_settings(uint32_t duration_seconds, uint32_t divider)
{
    if (duration_seconds < 60u) duration_seconds = 60u;
    if (duration_seconds > 1800u) duration_seconds = 1800u;
    if (divider < 1u) divider = 1u;
    if (divider > 100u) divider = 100u;
    game_duration_seconds = duration_seconds;
    ticket_divider = divider;
}

// Координаты белых овальных подложек
// {X, Y, WIDTH, HEIGHT}
static const int cat_eyes[8][2][4] =
{
    {{24, 25, 17, 18}, {46, 24, 16, 18}}, // sprite_1
    {{18, 33, 17,  9}, {43, 33, 17,  9}}, // sprite_2
    {{13, 26, 14, 17}, {34, 26, 17, 18}}, // sprite_3
    {{27, 28, 14,  9}, {50, 28, 13,  9}}, // sprite_4
    {{23, 27, 16, 17}, {43, 27, 16, 17}}, // sprite_5
    {{21, 28, 17, 17}, {42, 27, 17, 17}}, // sprite_6
    {{42, 38, 15, 17}, {61, 39, 14, 16}}, // sprite_7
    {{39, 34, 16, 16}, {58, 34, 16, 16}}  // sprite_8
};


#ifndef MOSQUITO_GPKG_ASSETS_ONLY
static const uint16_t *cat_sprites[8] =
{
    sprite_1, sprite_2, sprite_3, sprite_4,
    sprite_5, sprite_6, sprite_7, sprite_8
};
#endif

static const uint8_t digits[10][5] =
{
    {7, 5, 5, 5, 7},
    {2, 6, 2, 2, 7},
    {7, 1, 7, 4, 7},
    {7, 1, 7, 1, 7},
    {5, 5, 7, 1, 1},
    {7, 4, 7, 1, 7},
    {7, 4, 7, 5, 7},
    {7, 1, 1, 1, 1},
    {7, 5, 7, 5, 7},
    {7, 5, 7, 1, 7}
};

// Кириллический шрифт 5x7
// 0 З, 1 А, 2 Щ, 3 И, 4 Т, 5 В, 6 Р, 7 Е,
// 8 М, 9 Я, 10 Г, 11 Ы, 12 Н, 13 П, 14 Д,
// 15 О, 16 Ч, 17 К, 18 Б, 19 Л

static const uint8_t font5x7[][7] =
{
    // З
    {14,17,1,6,1,17,14},

    // А
    {14,17,17,31,17,17,17},

    // Щ
    {21,21,21,21,21,21,31},

    // И
    {17,19,21,25,17,17,17},

    // Т
    {31,4,4,4,4,4,4},

    // В
    {30,17,17,30,17,17,30},

    // Р
    {30,17,17,30,16,16,16},

    // Е
    {31,16,16,30,16,16,31},

    // М
    {17,27,21,21,17,17,17},

    // Я
    {15,17,17,15,5,9,17},

    // Г
    {31,16,16,16,16,16,16},

    // Ы
    {17,17,17,29,21,21,29},

    // Н
    {17,17,17,31,17,17,17},

    // П
    {31,17,17,17,17,17,17},

    // Д
    {14,10,10,10,10,31,17},

    // О
    {14,17,17,17,17,17,14},

    // Ч
    {17,17,17,15,1,1,1},

    // К
    {17,18,20,24,20,18,17},

    // Б
    {30,16,16,30,17,17,30},

    // Л
    {6,9,9,9,17,17,17},

    // Ш
    {17,17,17,21,21,21,31},
};

static void draw_char5x7(
    uint16_t *line,
    int y,
    int x,
    int letter)
{
    if (letter < 0 || letter >= 21)
        return;

    if (y < 2 || y >= 9)
        return;

    int row = y - 2;

    for (int col = 0; col < 5; col++)
    {
        if (font5x7[letter][row] & (1 << (4 - col)))
        {
            int px = x + col;

            if (px >= 0 && px < GAME_WIDTH)
                line[px] = COLOR_SCORE;
        }
    }

    // Нижний правый выступ буквы Щ
    if (letter == 2 && row == 6)
    {
        int px = x + 5;

        if (px >= 0 && px < GAME_WIDTH)
            line[px] = COLOR_SCORE;
    }
}


static void draw_text5x7(
    uint16_t *line,
    int y,
    const uint8_t *text,
    int length,
    int start_x)
{
    for (int i = 0; i < length; i++)
    {
        if (text[i] != 255)
            draw_char5x7(
                line,
                y,
                start_x + i * 7,
                text[i]
            );
    }
}



static void draw_result_text(
    uint16_t *line,
    int y,
    const uint8_t *text,
    int length,
    int start_x,
    int top_y)
{
    int row = y - top_y;

    if (row < 0 || row >= 7)
        return;

    for (int i = 0; i < length; i++)
    {
        if (text[i] == 255)
            continue;

        int letter = text[i];

        if (letter >= 21)
            continue;

        for (int col = 0; col < 5; col++)
        {
            if (font5x7[letter][row] & (1 << (4 - col)))
            {
                int px = start_x + i * 7 + col;

                if (px >= 0 && px < GAME_WIDTH)
                    line[px] = COLOR_SCORE;
            }
        }

        // Нижний правый выступ буквы Щ
if (letter == 2 && row == 6)
{
    int px = start_x + i * 7 + 5;

    if (px >= 0 && px < GAME_WIDTH)
        line[px] = COLOR_SCORE;
}

    }
}





static void draw_hud_panel(uint16_t *line, int y,
                           int x1, int x2,
                           int top, int bottom)
{
    if (y < top || y > bottom)
        return;

    for (int x = x1; x <= x2; x++)
    {
        int edge_x = (x == x1 || x == x2);
        int edge_y = (y == top || y == bottom);

        // Скруглённые углы
        if (edge_x && edge_y)
            continue;

        // Внешняя рамка
        if (edge_x || edge_y)
        {
            line[x] = COLOR_PANEL_EDGE;
        }
        // Внутреннее мягкое свечение
        else if (y == top + 1 || y == bottom - 1)
        {
            line[x] = COLOR_PANEL_LIGHT;
        }
        else
        {
            line[x] = COLOR_PANEL;
        }
    }
}



static void draw_top_labels(uint16_t *line, int y)
{
    static const uint8_t defense_label[] =
    {
        0, 1, 2, 3, 4, 1
        // ЗАЩИТА
    };

    static const uint8_t time_label[] =
    {
        5, 6, 7, 8, 9, 255, 3, 10, 6, 11
        // ВРЕМЯ ИГРЫ
    };

    static const uint8_t attack_label[] =
    {
        12, 1, 13, 1, 14, 7, 12, 3, 7

        // НАПАДЕНИЕ
    };

    draw_text5x7(line, y, defense_label, 6, 10);
    draw_text5x7(line, y, time_label, 10, 136);
    draw_text5x7(line, y, attack_label, 9, 240);
}


static void draw_text_line(
    uint16_t *line,
    int y,
    const char *text,
    int start_x)
{
    static const uint8_t letters[][5] =
    {
        {7,5,5,5,7}, // А (заглушка)
    };

    (void)letters;
    (void)line;
    (void)y;
    (void)text;
    (void)start_x;
}


static uint32_t next_random(void)
{
    random_seed = random_seed * 1664525u + 1013904223u;
    return random_seed;
}

static int min_int(int a, int b)
{
    return a < b ? a : b;
}

static int max_int(int a, int b)
{
    return a > b ? a : b;
}

static void draw_rect_line(
    uint16_t *line,
    int y,
    int x,
    int rect_y,
    int w,
    int h,
    uint16_t color)
{
    if (y < rect_y || y >= rect_y + h)
        return;

    int x0 = max_int(x, 0);
    int x1 = min_int(x + w, GAME_WIDTH);

    for (int px = x0; px < x1; px++)
        line[px] = color;
}


static void respawn_mosquito(int i)
{
    uint32_t side = next_random() % 4;

    if (side == 0)
    {
        mosquitoes[i].x = 5;
        mosquitoes[i].y = 30 + next_random() % 170;
    }
    else if (side == 1)
    {
        mosquitoes[i].x = GAME_WIDTH - MOSQUITO_SIZE - 5;
        mosquitoes[i].y = 30 + next_random() % 170;
    }
    else if (side == 2)
    {
        mosquitoes[i].x = 20 + next_random() % 280;
        mosquitoes[i].y = 25;
    }
    else
    {
        mosquitoes[i].x = 20 + next_random() % 280;
        mosquitoes[i].y = 220;
    }

    mosquitoes[i].speed = 0.7f + (next_random() % 50) / 100.0f;

    mosquitoes[i].vx = (float)((int)(next_random() % 200) - 100) / 100.0f;
    mosquitoes[i].vy = (float)((int)(next_random() % 200) - 100) / 100.0f;

    mosquitoes[i].attacking = 0;
    mosquitoes[i].attack_timer = 0;
    mosquitoes[i].flight_timer = 480 + next_random() % 420;
}


static int mosquito_hits_cat(Mosquito *m)
{
    return
        m->x < CAT_X + CAT_W &&
        m->x + MOSQUITO_SIZE > CAT_X &&
        m->y < CAT_Y + CAT_H &&
        m->y + MOSQUITO_SIZE > CAT_Y;
}

static void reset_game_state(void)
{
    kills = 0;
    attacks = 0;
    frame_count = 0;
    random_seed = 1234567;
    max_attackers = INITIAL_ATTACKERS;
    game_over = 0;

    result_score = 0;

    cat_state = CAT_STATE_IDLE;
    cat_frame = 0;
    cat_anim_timer = 0;

    mosquito_anim_frame = 0;
    mosquito_anim_timer = 0;

    for (int i = 0; i < MOSQUITO_COUNT; i++)
        respawn_mosquito(i);
    

}


void game_init(void)
{
    game_start_demo();
}

void game_start_demo(void)
{
    demo_mode = true;
    demo_frame_count = 0;
    mouse_cursor_visible = false;
    reset_game_state();
}

void game_start_play(void)
{
    demo_mode = false;
    demo_frame_count = 0;
    mouse_cursor_visible = false;
    reset_game_state();
}

bool game_is_over(void)
{
    return game_over != 0;
}

void game_mouse_input(int16_t dx, int16_t dy, uint8_t left_pressed)
{
    int next_x = mouse_cursor_x + dx;
    int next_y = mouse_cursor_y + dy;

    if (next_x < 2) next_x = 2;
    if (next_x > GAME_WIDTH - 3) next_x = GAME_WIDTH - 3;
    if (next_y < 29) next_y = 29;
    if (next_y > GAME_HEIGHT - 3) next_y = GAME_HEIGHT - 3;

    mouse_cursor_x = next_x;
    mouse_cursor_y = next_y;
    mouse_cursor_visible = true;

    if (demo_mode || game_over || !left_pressed)
        return;

    for (int i = 0; i < MOSQUITO_COUNT; i++)
    {
        Mosquito *mosquito = &mosquitoes[i];
        if ((float)mouse_cursor_x >= mosquito->x &&
            (float)mouse_cursor_x < mosquito->x + MOSQUITO_SPRITE_WIDTH &&
            (float)mouse_cursor_y >= mosquito->y &&
            (float)mouse_cursor_y < mosquito->y + MOSQUITO_SPRITE_HEIGHT)
        {
            kills++;
            respawn_mosquito(i);
            break;
        }
    }
}


static void draw_mosquito_sprite(
    uint16_t *line,
    int screen_y,
    int x,
    int y,
    int frame,
    int flip_x)
{
    int sprite_y = screen_y - y;

    if (sprite_y < 0 || sprite_y >= MOSQUITO_SPRITE_HEIGHT)
        return;

    if (frame < 0 || frame >= MOSQUITO_SPRITE_TOTAL)
    frame = 0;

#ifdef MOSQUITO_GPKG_ASSETS_ONLY
    uint16_t sprite_row[MOSQUITO_SPRITE_WIDTH];
    if (asset_row_reader == NULL ||
        !asset_row_reader(20u + (uint32_t)frame, (uint16_t)sprite_y,
                          sprite_row, MOSQUITO_SPRITE_WIDTH))
        return;
    const uint16_t *sprite = sprite_row;
#else
    const uint16_t *sprite = &mosquito_sprites[frame][sprite_y][0];
#endif

    for (int sx = 0; sx < MOSQUITO_SPRITE_WIDTH; sx++)
    {
        int screen_x = x + sx;

        if (screen_x < 0 || screen_x >= GAME_WIDTH)
            continue;

        int source_x = flip_x
            ? MOSQUITO_SPRITE_WIDTH - 1 - sx
            : sx;

        uint16_t color = sprite[source_x];

        if (color != MOSQUITO_SPRITE_TRANSPARENT)
            line[screen_x] = color;
    }
}




void game_update(void)
{
    int active_attackers = 0;

    for (int i = 0; i < MOSQUITO_COUNT; i++)
    {
        if (mosquitoes[i].attacking)
            active_attackers++;
    }

    if (game_over) return;


    // Анимация комар
    mosquito_anim_timer++;

if (mosquito_anim_timer >= MOSQUITO_ANIM_SPEED)
{
    mosquito_anim_timer = 0;

    mosquito_anim_frame++;

    if (mosquito_anim_frame >= MOSQUITO_SPRITE_COUNT)
        mosquito_anim_frame = 0;
}



    // Анимация котика
cat_anim_timer++;

if (cat_state == CAT_STATE_IDLE)
{
    if (cat_anim_timer >= CAT_ANIM_SPEED)
    {
        cat_anim_timer = 0;

        cat_frame++;

        if (cat_frame > 3)
            cat_frame = 0;
    }
}
else if (cat_state == CAT_STATE_BITTEN)
{
    if (cat_anim_timer >= 40)
    {
        cat_anim_timer = 0;

        if (cat_frame == 4)
            cat_frame = 5;
        else
        {
            cat_state = CAT_STATE_IDLE;
            cat_frame = 0;
        }
    }
}
else if (cat_state == CAT_STATE_ESCAPE)
{
    if (cat_anim_timer >= 40)
    {
        cat_anim_timer = 0;

        if (cat_frame == 6)
            cat_frame = 7;
        else
        {
            cat_state = CAT_STATE_IDLE;
            cat_frame = 0;
        }
    }
}




    if (demo_mode)
    {
        demo_frame_count++;
        max_attackers = INITIAL_ATTACKERS;
    }
    else
    {
        frame_count++;

        if (frame_count >= game_duration_seconds * GAME_FPS)
        {
            game_over = 1;
            result_score = (kills - attacks) / (int)ticket_divider;
            if (result_score < 0)
                result_score = 0;

            audio_mosquito_stop();
            game_engine_ticket_service_start((uint32_t)result_score);
            return;
        }

        max_attackers = INITIAL_ATTACKERS +
            frame_count / DIFFICULTY_INTERVAL;

        if (max_attackers > MAX_ATTACKERS)
            max_attackers = MAX_ATTACKERS;
    }

    for (int i = 0; i < MOSQUITO_COUNT; i++)
    {
        Mosquito *m = &mosquitoes[i];

        // Свободный полёт
        if (!m->attacking)
        {
            m->flight_timer--;

            // Небольшое случайное изменение направления
            if (next_random() % 25 == 0)
            {
                m->vx += ((int)(next_random() % 100) - 50) / 100.0f;
                m->vy += ((int)(next_random() % 100) - 50) / 100.0f;
            }

            // Ограничиваем скорость по каждой оси
            if (m->vx > 1.0f) m->vx = 1.0f;
            if (m->vx < -1.0f) m->vx = -1.0f;
            if (m->vy > 1.0f) m->vy = 1.0f;
            if (m->vy < -1.0f) m->vy = -1.0f;

            // Движение
            m->x += m->vx * m->speed;
            m->y += m->vy * m->speed;

            // Переход через границы экрана
            if (m->x < -MOSQUITO_SIZE)
                m->x = GAME_WIDTH;
            else if (m->x > GAME_WIDTH)
                m->x = -MOSQUITO_SIZE;

            if (m->y < -MOSQUITO_SIZE)
                m->y = GAME_HEIGHT;
            else if (m->y > GAME_HEIGHT)
                m->y = -MOSQUITO_SIZE;

            // Иногда комар решает атаковать кота
            if (m->flight_timer <= 0 &&
    active_attackers < max_attackers)
{
    m->attacking = 1;
    m->attack_timer = 180;

    // Запускаем звук атаки этого комара
    audio_mosquito_attack(i);

    active_attackers++;
}
        }
        else
        {
            // Резкий бросок к коту
            float target_x = CAT_X + CAT_W / 2.0f;
            float target_y = CAT_Y + CAT_H / 2.0f;

            float dx = target_x - (m->x + MOSQUITO_SIZE / 2.0f);
            float dy = target_y - (m->y + MOSQUITO_SIZE / 2.0f);

            float distance = dx > 0 ? dx : -dx;
            float abs_dy = dy > 0 ? dy : -dy;

            if (abs_dy > distance)
                distance = abs_dy;

            if (distance > 0)
            {
                m->x += dx / distance * 2.0f;
                m->y += dy / distance * 2.0f;
            }

            m->attack_timer--;

            if (mosquito_hits_cat(m))
{
    if (!demo_mode)
        attacks++;

    // Котика укусили
    cat_state = CAT_STATE_BITTEN;
    cat_frame = 4;
    cat_anim_timer = 0;

    respawn_mosquito(i);
}
           else if (m->attack_timer <= 0)
{
    // Комар улетает
    cat_state = CAT_STATE_ESCAPE;
    cat_frame = 6;
    cat_anim_timer = 0;

    m->attacking = 0;
    m->flight_timer = 600 + next_random() % 480;
}
        }
    }

    // =====================================
    // ВЗАИМНОЕ ОТТАЛКИВАНИЕ КОМАРОВ
    // =====================================

    for (int i = 0; i < MOSQUITO_COUNT; i++)
    {
        Mosquito *a = &mosquitoes[i];

        if (a->attacking)
            continue;

        for (int j = i + 1; j < MOSQUITO_COUNT; j++)
        {
            Mosquito *b = &mosquitoes[j];

            if (b->attacking)
                continue;

            float dx = b->x - a->x;
            float dy = b->y - a->y;

            float ax = dx < 0 ? -dx : dx;
            float ay = dy < 0 ? -dy : dy;

            float distance = ax > ay ? ax : ay;

            if (distance < 24.0f)
            {
                if (distance < 0.01f)
                {
                    dx = 1.0f;
                    dy = 0.0f;
                    distance = 1.0f;
                }

                float nx = dx / distance;
                float ny = dy / distance;

                float force;

                if (distance < 10.0f)
                {
                    // Столкновение — сильный разлёт
                    force = 0.75f;

                    a->x -= nx * 1.5f;
                    a->y -= ny * 1.5f;

                    b->x += nx * 1.5f;
                    b->y += ny * 1.5f;
                }
                else
                {
                    // Плавное избегание друг друга
                    force = 0.12f * (24.0f - distance) / 14.0f;
                }

                a->vx -= nx * force;
                a->vy -= ny * force;

                b->vx += nx * force;
                b->vy += ny * force;

                // Ограничение скорости
                if (a->vx > 1.0f) a->vx = 1.0f;
                if (a->vx < -1.0f) a->vx = -1.0f;
                if (a->vy > 1.0f) a->vy = 1.0f;
                if (a->vy < -1.0f) a->vy = -1.0f;

                if (b->vx > 1.0f) b->vx = 1.0f;
                if (b->vx < -1.0f) b->vx = -1.0f;
                if (b->vy > 1.0f) b->vy = 1.0f;
                if (b->vy < -1.0f) b->vy = -1.0f;
            }
        }
    }

        // Передаём координаты всех комаров в звуковую систему
    for (int i = 0; i < MOSQUITO_COUNT; i++)
    {
        audio_set_mosquito_position(
            i,
            mosquitoes[i].x,
            mosquitoes[i].y,
            1
        );
    }

}




static void draw_cat(uint16_t *line, int y)
{
    int frame = cat_frame;

    if (frame < 0 || frame >= 8)
        frame = 0;

    int sprite_y = y - CAT_Y;

    if (sprite_y < 0 || sprite_y >= SPRITE_HEIGHT)
        return;

#ifdef MOSQUITO_GPKG_ASSETS_ONLY
    uint16_t sprite_row[SPRITE_WIDTH];
    if (asset_row_reader == NULL ||
        !asset_row_reader(10u + (uint32_t)frame, (uint16_t)sprite_y,
                          sprite_row, SPRITE_WIDTH))
        return;
    const uint16_t *sprite = sprite_row;
#else
    const uint16_t *sprite = cat_sprites[frame] + sprite_y * SPRITE_WIDTH;
#endif


    

// Овальные белые подложки под глаза
for (int eye = 0; eye < 2; eye++)
{
    int ex = cat_eyes[frame][eye][0];
    int ey = cat_eyes[frame][eye][1];
    int ew = cat_eyes[frame][eye][2];
    int eh = cat_eyes[frame][eye][3];

    int dy = 2 * sprite_y - (2 * ey + eh - 1);

    for (int x = ex; x < ex + ew; x++)
    {
        int dx = 2 * x - (2 * ex + ew - 1);

        // Проверка принадлежности пикселя эллипсу
        if (dx * dx * eh * eh +
            dy * dy * ew * ew <=
            ew * ew * eh * eh)
        {
            int sx = CAT_X + x;

            if (sx >= 0 && sx < GAME_WIDTH)
                line[sx] = 0xFFFF;
        }
    }
}



    for (int x = 0; x < SPRITE_WIDTH; x++)
    {
        int screen_x = CAT_X + x;

        if (screen_x < 0 || screen_x >= GAME_WIDTH)
            continue;

        uint16_t color = sprite[x];

        if (color != SPRITE_TRANSPARENT)
    line[screen_x] = color;
    }
}



static void draw_counter_line(
    uint16_t *line,
    int y,
    int value,
    int start_x)
{
    if (y < 12 || y >= 27)
        return;

    value %= 10000;

    int nums[4] =
    {
        (value / 1000) % 10,
        (value / 100) % 10,
        (value / 10) % 10,
        value % 10
    };

    int row = (y - 12) / 3;
    int offset = (y - 12) % 3;

    if (row >= 5 || offset >= 2)
        return;

    for (int n = 0; n < 4; n++)
    {
        for (int col = 0; col < 3; col++)
        {
            if (digits[nums[n]][row] & (1 << (2 - col)))
            {
                int x = start_x + n * 13 + col * 3;

                line[x] = COLOR_SCORE;
                line[x + 1] = COLOR_SCORE;
            }
        }
    }
}





static void draw_result_number(
    uint16_t *line,
    int y,
    int value,
    int start_x,
    int top_y)
{
    if (y < top_y || y >= top_y + 15)
        return;

    if (value < 0)
        value = 0;

    if (value > 9999)
        value = 9999;

    int nums[4] =
    {
        (value / 1000) % 10,
        (value / 100) % 10,
        (value / 10) % 10,
        value % 10
    };

    int row = (y - top_y) / 3;
    int offset = (y - top_y) % 3;

    if (row >= 5 || offset >= 2)
        return;

    for (int n = 0; n < 4; n++)
    {
        for (int col = 0; col < 3; col++)
        {
            if (digits[nums[n]][row] & (1 << (2 - col)))
            {
                int x = start_x + n * 13 + col * 3;

                if (x >= 0 && x + 1 < GAME_WIDTH)
                {
                    line[x] = COLOR_SCORE;
                    line[x + 1] = COLOR_SCORE;
                }
            }
        }
    }
}





static void draw_game_timer(uint16_t *line, int y)
{
    if (y < 12 || y >= 27)
        return;

    int seconds = (int)game_duration_seconds - (int)(frame_count / GAME_FPS);

    if (seconds < 0)
        seconds = 0;

    int minutes = seconds / 60;
    int secs = seconds % 60;

    int nums[4] =
    {
        minutes / 10,
        minutes % 10,
        secs / 10,
        secs % 10
    };

    int row = (y - 12) / 3;
    int offset = (y - 12) % 3;

    // Цифры
    if (row < 5 && offset < 2)
    {
        int positions[4] = {148, 161, 178, 191};

        for (int n = 0; n < 4; n++)
        {
            for (int col = 0; col < 3; col++)
            {
                if (digits[nums[n]][row] & (1 << (2 - col)))
                {
                    int x = positions[n] + col * 3;

                    line[x] = COLOR_SCORE;
                    line[x + 1] = COLOR_SCORE;
                }
            }
        }
    }

    // Двоеточие
    if (y == 14 || y == 15 || y == 20 || y == 21)
    {
        line[172] = COLOR_SCORE;
        line[173] = COLOR_SCORE;
    }
}


static void draw_demo_indicator(uint16_t *line, int y)
{
    static const uint8_t glyphs[4][5] =
    {
        {6, 5, 5, 5, 6}, {7, 4, 6, 4, 7},
        {5, 7, 7, 5, 5}, {2, 5, 5, 5, 2}
    };
    if (((demo_frame_count / 30u) & 1u) != 0u || y < 12 || y >= 27)
        return;
    int row = (y - 12) / 3;
    int subrow = (y - 12) % 3;
    if (row >= 5 || subrow >= 2)
        return;
    for (int letter = 0; letter < 4; letter++)
        for (int col = 0; col < 3; col++)
            if (glyphs[letter][row] & (1u << (2 - col)))
            {
                int x = 151 + letter * 9 + col * 2;
                if (x >= 0 && x + 1 < GAME_WIDTH)
                {
                    line[x] = COLOR_SCORE;
                    line[x + 1] = COLOR_SCORE;
                }
            }
}

static void draw_mouse_cursor(uint16_t *line, int y)
{
    if (!mouse_cursor_visible) return;
    if (y == mouse_cursor_y)
        for (int x = mouse_cursor_x - 4; x <= mouse_cursor_x + 4; x++)
            if (x >= 1 && x < GAME_WIDTH - 1) line[x] = COLOR_SCORE;
    if (y >= mouse_cursor_y - 4 && y <= mouse_cursor_y + 4)
        line[mouse_cursor_x] = COLOR_SCORE;
}





void game_draw_line(uint16_t *line, int y)
{

    



    if (y < 0 || y >= GAME_HEIGHT)
    return;

if (y >= BACKGROUND_HEIGHT)
    return;

#ifdef MOSQUITO_GPKG_ASSETS_ONLY
if (asset_row_reader == NULL ||
    !asset_row_reader(1u, (uint16_t)y, line, BACKGROUND_WIDTH))
{
    for (int x = 0; x < BACKGROUND_WIDTH; x++)
        line[x] = COLOR_BG;
}
#else
for (int x = 0; x < BACKGROUND_WIDTH; x++)
    line[x] = game_background[y][x];
#endif

    // Рамка толщиной 1 пиксель
if (y == 0 || y == GAME_HEIGHT - 1)
{
    for (int x = 0; x < GAME_WIDTH; x++)
        line[x] = COLOR_BORDER;

    return;
}

line[0] = COLOR_BORDER;
line[GAME_WIDTH - 1] = COLOR_BORDER;



    
    // Комары — анимированные спрайты
    for (int i = 0; i < MOSQUITO_COUNT; i++)
    {
       
int flip_x;
int sprite_frame;

if (mosquitoes[i].attacking)
{
    // Во время атаки используем кадр fast dash
    sprite_frame = 5;

    // Комар смотрит в сторону кота
    flip_x =
        (CAT_X + CAT_W / 2) <
        ((int)mosquitoes[i].x + MOSQUITO_SPRITE_WIDTH / 2);
}
else
{
    // Обычная анимация полёта: кадры 0–3
    sprite_frame = mosquito_anim_frame;

    flip_x = mosquitoes[i].vx < 0.0f;
}

draw_mosquito_sprite(
    line,
    y,
    (int)mosquitoes[i].x,
    (int)mosquitoes[i].y,
    sprite_frame,
    flip_x
);
    }


    // Кот
    draw_cat(line, y);

// Верхняя информационная панель
if (y >= 2 && y < 27)
{
    // Панель защиты
draw_hud_panel(line, y, 7, 65, 1, 27);

// Панель времени
draw_hud_panel(line, y, 133, 207, 1, 27);

// Панель нападения
draw_hud_panel(line, y, 237, 310, 1, 27);

    draw_top_labels(line, y);

    // Защита
    draw_counter_line(line, y, kills, 10);

    // Время игры
    if (demo_mode)
        draw_demo_indicator(line, y);
    else
        draw_game_timer(line, y);

    // Нападение
    draw_counter_line(line, y, attacks, 250);
}



    // Итоговое окно после окончания игры
    if (game_over)
    {
        // Затемнённая область окна
        if (y >= 65 && y <= 175)
        {
            for (int x = 45; x <= 275; x++)
                line[x] = COLOR_PANEL;
        }

        // Верхняя и нижняя границы окна
        if (y == 65 || y == 175)
        {
            for (int x = 45; x <= 275; x++)
                line[x] = COLOR_PANEL_EDGE;
        }

        // Боковые границы
        if (y >= 65 && y <= 175)
        {
            line[45] = COLOR_PANEL_EDGE;
            line[275] = COLOR_PANEL_EDGE;
        }


        // ИГРА ОКОНЧЕНА
static const uint8_t title[] =
{
    3, 10, 6, 1, 255, 15, 17, 15, 12, 16, 7, 12, 1
};

draw_result_text(line, y, title, 13, 115, 78);


// ЗАЩИТА
static const uint8_t defense_text[] =
{
    0, 1, 2, 3, 4, 1
};

draw_result_text(line, y, defense_text, 6, 65, 103);


// НАПАДЕНИЕ
static const uint8_t attack_text[] =
{
    12, 1, 13, 1, 14, 7, 12, 3, 7
};

draw_result_text(line, y, attack_text, 9, 65, 123);


// БИЛЕТОВ К ВЫДАЧЕ
static const uint8_t tickets_text[] =
{
    18, 3, 19, 7, 4, 15, 5, 255,
    17, 255, 5, 11, 14, 1, 16, 7
};

draw_result_text(line, y, tickets_text, 16, 65, 145);

                // Значение защиты
        draw_result_number(line, y, kills, 205, 98);

        // Значение нападения
        draw_result_number(line, y, attacks, 205, 118);

        // Количество билетов
        draw_result_number(line, y, result_score, 205, 140);

        // Show an explicit dispenser fault instead of leaving a silent result window.
        if (game_engine_ticket_service_has_fault())
        {
            static const uint8_t ticket_error_text[] =
            {
                15, 20, 3, 18, 17, 1, 255, 18, 3, 19, 7, 4, 15, 5
            };
            if (y >= 159 && y < 169)
                for (int x = 56; x <= 264; ++x)
                    line[x] = 0xA000;
            draw_result_text(line, y, ticket_error_text, 14, 111, 160);
        }

        draw_mouse_cursor(line, y);
        return;
    }

    draw_mouse_cursor(line, y);
}

void game_draw(uint16_t *framebuffer)
{
    for (int y = 0; y < GAME_HEIGHT; y++)
        game_draw_line(&framebuffer[y * GAME_WIDTH], y);
}
