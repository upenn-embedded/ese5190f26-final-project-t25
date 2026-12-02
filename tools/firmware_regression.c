/* Native execution of production code. Register/ADC/IMU/time mocks only. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <avr/io.h>
#include "st7735.h"
#include "font5x7.h"
#include "motor.h"
#define main firmware_main
#include "../firmware/src/MVPdemo_main.c"
#undef main

uint8_t DDRC, PORTC, DDRE, PORTE, DIDR0, PRR0, UCSR0A, UCSR0B,
    UCSR0C, UBRR0H, UBRR0L, UDR0, CLKPR;
static uint16_t adc[8];
static unsigned adc_reads[8], motor_starts, motor_stops, imu_frames;
static uint32_t clock_ms;
static bool loop_mode, pc_test;
static unsigned lcd_draws;
static uint8_t motor_output;
static uint16_t lcd_pixels[LCD_HEIGHT][LCD_WIDTH];
static char lcd_chars[LCD_HEIGHT][LCD_WIDTH];
static jmp_buf loop_exit;
static char output[400000];
static size_t used;
void USART0_UDRE_vect(void);
void USART0_RX_vect(void);

static void drain(void)
{
    while (UCSR0B & (1 << UDRIE0)) {
        USART0_UDRE_vect();
        if (UCSR0B & (1 << UDRIE0)) {
            assert(used + 1U < sizeof(output));
            output[used++] = (char)UDR0;
        }
    }
    output[used] = 0;
}

static void clear_output(void) { drain(); used = 0; output[0] = 0; }
void adc_init(void) { }
uint16_t adc_read(uint8_t channel) { assert(channel < 8); ++adc_reads[channel]; return adc[channel]; }
uint8_t board_initialize(void) { uart_log_initialize(); return 0; }
void motor_init(void) { motor_output = 0; }
void motor_set_percent(uint8_t value) { motor_output = value; if (value) ++motor_starts; }
void motor_stop(void) { motor_output = 0; ++motor_stops; }
uint32_t time_now_ms(void)
{
    if (loop_mode) {
        ++clock_ms;
        motor_cue_tick();
        /* Real UART interrupts normally drain the queue; impose 1.5 s congestion. */
        if (clock_ms < 3000U || clock_ms > 4500U) drain();
        if (clock_ms >= 11000U) longjmp(loop_exit, 1);
    }
    return clock_ms;
}
bool time_has_elapsed(uint32_t start, uint16_t duration) { return time_now_ms() - start >= duration; }
void imu_initialize(void) { }
void imu_log_configuration(void) { log_begin_line(); LOG_TEXT("#C,ODR=104,A=8g,G=1000dps"); log_send_line(); }
void buttons_initialize(void) { }
button_event_t buttons_take_event(void) { return BUTTON_NONE; }
void lcd_initialize(void) { memset(lcd_chars, ' ', sizeof(lcd_chars)); }
void lcd_set_flipped(bool flipped) { (void)flipped; }
void lcd_fill_rect(uint8_t x,uint8_t y,uint8_t w,uint8_t h,uint16_t c)
{
    assert(x+w <= LCD_WIDTH && y+h <= LCD_HEIGHT && (uint16_t)w*h <= LCD_CHUNK_PIXELS);
    for (unsigned row=y;row<y+h;++row) for (unsigned col=x;col<x+w;++col) {
        lcd_pixels[row][col]=c; lcd_chars[row][col]=' ';
    }
    ++lcd_draws;
}
void lcd_draw_char(uint8_t x,uint8_t y,char c,uint8_t s,uint16_t fg,uint16_t bg)
{
    assert(x+LCD_CELL_WIDTH*s <= LCD_WIDTH && y+LCD_CELL_HEIGHT*s <= LCD_HEIGHT);
    assert(c >= FONT_FIRST_CHAR && c <= FONT_LAST_CHAR);
    for (unsigned row=0;row<LCD_CELL_HEIGHT*s;++row)
        for (unsigned col=0;col<LCD_CELL_WIDTH*s;++col) {
            bool lit = col/s < FONT_COLUMNS && (font5x7[(unsigned char)c-FONT_FIRST_CHAR][col/s] & (1U << (row/s)));
            lcd_pixels[y+row][x+col] = lit ? fg : bg;
        }
    lcd_chars[y][x]=c;
    ++lcd_draws;
}
bool imu_service(imu_frame_t *frame)
{
    static uint32_t previous;
    static bool started_imu_cal, started_fsr_cal;
    if (!started_imu_cal && clock_ms >= 200U) {
        if (pc_test) app_command('p', clock_ms);
        app_command('c', clock_ms); started_imu_cal = true;
    }
    if (!started_fsr_cal && clock_ms >= 230U) {
        app_command('f', clock_ms); started_fsr_cal = true;
    }
    if (pc_test) runtime_mode_command('h', clock_ms);
    if (clock_ms - previous < 10U) return false;
    previous = clock_ms;
    *frame = (imu_frame_t){.seq=++imu_frames, .t_ms=clock_ms, .t_read_ms=clock_ms, .io_error=IO_OK};
    frame->gyro_raw[0] = 10;
    frame->gyro_raw[1] = -10;
    frame->gyro_raw[2] = 20;
    return true;
}
void log_raw_sample(const imu_frame_t *frame)
{
    log_begin_line(); LOG_TEXT("S,"); log_uint32(frame->seq);
    LOG_TEXT(",mock"); log_send_line();
}
void log_imu_error(imu_error_t error) { (void)error; }
#ifdef IMU_PCA9546A
bool imu_service_secondary(imu_frame_t *frame) { (void)frame; return false; }
void log_secondary_imu_sample(const imu_frame_t *frame) { (void)frame; }
void log_secondary_imu_error(imu_error_t error) { (void)error; }
#endif

static imu_frame_t sample(uint32_t seq, uint32_t t)
{
    imu_frame_t frame = {.seq=seq, .t_ms=t, .t_read_ms=t+2, .io_error=IO_OK};
    frame.gyro_raw[0]=10; frame.gyro_raw[1]=-10; frame.gyro_raw[2]=20;
    return frame;
}

static void test_format(void)
{
    char expected[32];
    for (uint32_t n=0; n<=65535U; ++n) {
        clear_output(); log_begin_line(); log_uint16((uint16_t)n);
        assert(log_send_line()); drain();
        snprintf(expected,sizeof(expected),"%lu\r\n",(unsigned long)n);
        assert(strcmp(output,expected)==0);
    }
    for (int32_t n=-32768; n<=32767; ++n) {
        clear_output(); log_begin_line(); log_int16((int16_t)n);
        assert(log_send_line()); drain();
        snprintf(expected,sizeof(expected),"%ld\r\n",(long)n);
        assert(strcmp(output,expected)==0);
    }
    clear_output(); log_begin_line(); log_uint32(UINT32_MAX);
    assert(log_send_line()); drain(); assert(strcmp(output,"4294967295\r\n")==0);
    uint32_t before=log_dropped_lines();
    for (int i=0;i<4;++i) {
        log_begin_line(); for (int j=0;j<100;++j) log_character('x'); log_send_line();
    }
    assert(log_dropped_lines()>before); drain();
}

static void receive_byte(uint8_t byte, uint8_t flags)
{
    UCSR0A = flags;
    UDR0 = byte;
    USART0_RX_vect();
}

static void test_uart_rx(void)
{
    uint8_t command;
    log_set_enabled(false);
    assert(UCSR0B & (1 << RXCIE0));
    receive_byte('p', 0);
    receive_byte('x', 1 << FE0);
    receive_byte('x', 1 << DOR0);
    receive_byte('h', 0);
    assert(uart_read_command(&command) && command == 'p');
    assert(uart_read_command(&command) && command == 'h');
    assert(!uart_read_command(&command));

    for (uint8_t i = 0; i < 16U; ++i) receive_byte(i, 0);
    assert(uart_dropped_rx() == 3U);
    for (uint8_t i = 0; i < 15U; ++i)
        assert(uart_read_command(&command) && command == i);
    assert(!uart_read_command(&command));
}

static void test_fsr(void)
{
    fsr_data_t data={0};
    const uint8_t map[]={3,1,2,0,4,5,6,7};
    fsr_init();
    for (int i=0;i<8;++i) adc[i]=(uint16_t)(10+i);
    fsr_update(0,&data);
    for (int i=0;i<8;++i) {
        assert(data.raw[i]==10+map[i]); assert(adc_reads[i]==2);
    }
    fsr_cal_start();
    for (uint16_t n = 1; n < FSR_CAL_SAMPLES; ++n) fsr_update(n * FSR_PERIOD_MS, &data);
    assert(fsr_cal_state() == FSR_CAL_RUNNING);
    fsr_update(1000U, &data);
    assert(fsr_cal_state()==FSR_CAL_READY);
    for (int i=0;i<8;++i) assert(fsr_baseline((uint8_t)i)==10+map[i]);
    for (uint16_t elapsed = 0; elapsed < 90U; elapsed += FSR_PERIOD_MS) {
        for (int i = 0; i < 8; ++i)
            adc[i] = (uint16_t)(10 + i + (elapsed < 30U || elapsed >= 60U ? 100 : 0));
        fsr_update(1010U + elapsed, &data);
        if (elapsed <= 20U) assert(data.foot[0].contact == (elapsed == 20U));
    }
    for (int i=0;i<2;++i) {
        assert(data.foot[i].contact); assert(data.foot[i].cycle_ms==60);
        assert(data.foot[i].stance_ms==30); assert(data.foot[i].swing_ms==30);
    }
    fsr_sample_gap(&data); assert(fsr_cal_state()==FSR_CAL_READY);
    assert(!data.foot[0].have_ic && data.foot[0].cycle_ms==0);
    fsr_cal_start(); fsr_sample_gap(&data); assert(fsr_cal_state()==FSR_CAL_FAILED);
    fsr_cal_start();
    for (int i=0;i<8;++i) adc[i]=120;
    for (uint16_t n = 0; n < FSR_CAL_SAMPLES; ++n) fsr_update(n * FSR_PERIOD_MS, &data);
    assert(fsr_cal_state()==FSR_CAL_FAILED);
}

static void test_calibration(void)
{
    calibration_command(0U, 'c',0);
    imu_frame_t frame;
    for (uint32_t seq=1;seq<=802;++seq) {
        frame=sample(seq,(seq-1U)*10U);
        if (seq%34U==0U) frame.t_ms-=10U; /* FIFO estimate ties, read time advances. */
        assert(calibration_process_frame(0U, &frame));
        calibration_service(frame.t_read_ms); drain();
    }
    assert(frame.cal_valid && !calibration_busy());
    assert(frame.gyro_mdps[0]==0 && frame.gyro_mdps[1]==0 && frame.gyro_mdps[2]==0);
    assert(strstr(output,"#K,state=READY") && strstr(output,"q8x=2560,q8y=-2560,q8z=5120"));
    calibration_command(0U, 'c',8020);
    frame=sample(804,8030); /* skipped frame */
    assert(!calibration_process_frame(0U, &frame)); assert(!frame.cal_valid && !calibration_busy());
    clear_output(); calibration_service(8032); drain(); assert(strstr(output,"reason=GAP"));
    calibration_command(0U, 'c',8040);
    calibration_service(8073); drain(); assert(!calibration_busy());
    calibration_command(0U, 'c',8080);
    frame=sample(805,8040); frame.io_error=IO_FIFO_OVR;
    assert(!calibration_process_frame(0U, &frame)); assert(!calibration_busy());
}

static void walk_channel(uint8_t channel, uint32_t offset)
{
    const int16_t gz[]={1000,-3000,-4000,-1000,0,0};
    for (uint32_t i=0;i<6;++i) {
        imu_frame_t frame=sample(i+1,offset+i*10U);
        frame.gyro_raw[2]=gz[i]; frame.accel_raw[1]=i==4 ? 3000:0;
        gait_process_frame(channel, &frame); drain();
    }
}

static void walk(uint32_t offset) { walk_channel(0U, offset); }

static void test_gait(void)
{
    walk(0); walk(1000);
    assert(strstr(output,"P,1040,1000,960,40\r\n"));
    gait_reset(0U); clear_output(); walk(2000);
    assert(!strstr(output,"\nP,")); /* no cycle spanning reset/calibration/gap */
    gait_reset(0U); clear_output(); walk(UINT32_MAX-200U); walk(799U);
    assert(strstr(output,"P,839,1000,960,40\r\n"));
}

static void test_commands(void)
{
    app_command('c',0); assert(motor_stops==1 && calibration_busy());
    app_command('s',0); assert(motor_starts==0);
    app_command('f',0); assert(fsr_cal_state()==FSR_CAL_RUNNING);
    app_command('s',0); assert(motor_starts==0);
    app_command('x',0); assert(!calibration_busy() && fsr_cal_state()==FSR_CAL_IDLE);
    app_command('s',0); assert(motor_starts==1);
}

static motor_cue_status_t cue_status(void)
{
    motor_cue_status_t value;
    motor_cue_get_status(&value);
    return value;
}

static void test_pacing_timer(void)
{
    const uint16_t periods[]={1000,857,750,667,600,545,500,462,429,400,375,353,333};
    motor_cue_init();
    assert(!cue_status().running && motor_output==0);
    for (unsigned i=0;i<sizeof(periods)/sizeof(periods[0]);++i) {
        motor_cue_stop();
        assert(motor_cue_set_cadence((uint8_t)(60+10*i)));
        assert(cue_status().period_ms==periods[i] && !cue_status().running && motor_output==0);
        assert(motor_cue_command('s') && motor_output==100);
        for (unsigned t=1;t<=2U*periods[i];++t) {
            motor_cue_tick();
            assert(motor_output==(t%periods[i]<150U ? 100:0));
        }
    }
    motor_cue_stop();
    for (unsigned t=0;t<5000;++t) motor_cue_tick();
    assert(motor_output==0 && !cue_status().running);
    assert(!motor_cue_set_cadence(0) && !motor_cue_set_cadence(59));
    assert(!motor_cue_set_cadence(181) && !motor_cue_set_cadence(65));
    assert(cue_status().period_ms==333);
    assert(motor_cue_command('1') && cue_status().period_ms==1000);
    assert(motor_cue_command('2') && cue_status().period_ms==667);
    assert(motor_cue_command('3') && cue_status().period_ms==500);
    motor_cue_command('s'); motor_cue_command('-');
    assert(motor_output==90 && cue_status().duty_pct==90);
    for (unsigned t=0;t<150;++t) motor_cue_tick();
    assert(motor_output==0 && cue_status().running);
    assert(motor_cue_set_cadence(180) && motor_output==90);
    for (unsigned t=0;t<150;++t) motor_cue_tick();
    assert(motor_output==0);
    motor_cue_command('m'); motor_cue_tick();
    assert(!cue_status().running && motor_output==0);
    assert(!motor_cue_command('z'));
}

static void render_ui(void)
{
    for (unsigned i=0;i<600;++i) { ++clock_ms; motor_cue_tick(); ui_service(clock_ms); }
}

static void assert_lcd_text(unsigned x,unsigned y,unsigned scale,const char *expected)
{
    while (*expected) {
        if (lcd_chars[y][x] != *expected)
            fprintf(stderr, "LCD (%u,%u) expected '%c' got '%c'\n", x, y, *expected, lcd_chars[y][x]);
        assert(lcd_chars[y][x] == *expected++);
        x += LCD_CELL_WIDTH * scale;
    }
}

static void save_lcd(const char *name)
{
    const char *prefix=getenv("GAITSENSE_LCD_PREVIEW");
    if (!prefix) return;
    char path[1024];
    snprintf(path,sizeof(path),"%s_%s.ppm",prefix,name);
    FILE *file=fopen(path,"wb"); assert(file);
    fprintf(file,"P6\n%u %u\n255\n",LCD_WIDTH,LCD_HEIGHT);
    for (unsigned y=0;y<LCD_HEIGHT;++y) for (unsigned x=0;x<LCD_WIDTH;++x) {
        uint16_t c=lcd_pixels[y][x];
        fputc(((c>>11)&31)*255/31,file); fputc(((c>>5)&63)*255/63,file); fputc((c&31)*255/31,file);
    }
    fclose(file);
}

static void test_pacing_ui(void)
{
    runtime_mode_initialize(); motor_cue_init(); ui_initialize();
    for (int i=0;i<5;++i) ui_button(BUTTON_A_SHORT,clock_ms);
    render_ui(); assert_lcd_text(4,19,2,"Pacing"); assert_lcd_text(4,40,3,"60 ");
    assert(!cue_status().running && !runtime_mode_pc());
    for (unsigned rate=70;rate<=180;rate+=10) {
        ui_button(BUTTON_B_SHORT,clock_ms);
        assert(cue_status().period_ms==(60000U+rate/2U)/rate);
        assert(!cue_status().running && motor_output==0);
    }
    render_ui(); assert_lcd_text(4,40,3,"180"); save_lcd("180_off");
    ui_button(BUTTON_B_SHORT,clock_ms);
    assert(cue_status().period_ms==1000);
    render_ui(); assert_lcd_text(4,40,3,"60 "); /* Clear the old third digit. */
    ui_button(BUTTON_B_LONG,clock_ms); assert(cue_status().running && motor_output==100);
    ui_button(BUTTON_A_SHORT,clock_ms); render_ui(); assert(cue_status().running);
    for (int i=0;i<5;++i) ui_button(BUTTON_A_SHORT,clock_ms);
    app_command('p',clock_ms); app_command('2',clock_ms);
    render_ui(); assert_lcd_text(4,40,3,"90 "); assert_lcd_text(116,24,1,"ON"); save_lcd("90_on");
    runtime_mode_service(clock_ms+3000U); assert(!runtime_mode_pc() && cue_status().running);
    clear_output();
    app_command('c',clock_ms); assert(calibration_busy() && !cue_status().running && motor_output==0);
    assert(!app_set_cadence(100));
    ui_button(BUTTON_B_SHORT,clock_ms); ui_button(BUTTON_B_LONG,clock_ms);
    assert(cue_status().period_ms==667 && !cue_status().running);
    render_ui(); assert_lcd_text(116,24,1,"LOCKED"); save_lcd("calibration");
    app_command('x',clock_ms); app_command('f',clock_ms);
    ui_button(BUTTON_B_SHORT,clock_ms); ui_button(BUTTON_B_LONG,clock_ms);
    assert(cue_status().period_ms==667 && !cue_status().running);
    app_fsr_abort();
    ui_button(BUTTON_B_LONG,clock_ms); assert(cue_status().running);
    ui_button(BUTTON_B_SHORT,clock_ms); assert(cue_status().period_ms==600 && cue_status().running);
    ui_button(BUTTON_B_LONG,clock_ms); assert(!cue_status().running && motor_output==0);
    drain(); assert(used==0U && !runtime_mode_pc());
}

static void test_congestion(void)
{
    loop_mode=true; pc_test=true;
    if (setjmp(loop_exit)==0) firmware_main();
    loop_mode=false; drain();
    assert(imu_frames>900U); assert(fsr_log_seq>1000U);
    assert(adc_reads[0] / 2U > 10000U / FSR_PERIOD_MS);
    assert(fsr_log_seq == adc_reads[0] / (2U * FSR_SAMPLES_PER_LOG));
    assert(imu_dropped>0U && log_dropped_lines()>0U);
    assert(fsr_cal_state()==FSR_CAL_READY && !calibration_busy());
    assert(strstr(output,"#K,state=READY"));
    assert(strstr(output,"#C,app=MVPdemo,motor=1,processing=hybrid,protocol=gait2"));
#if FSR_PERIOD_MS == 5U
    assert(strstr(output, "fsr_period_ms=5,fsr_log_period_ms=10"));
#endif
    assert(strstr(output,"#D,t_ms=") && strstr(output,"tx_dropped="));
}

static void test_offline(void)
{
    loop_mode=true;
    if (setjmp(loop_exit)==0) firmware_main();
    loop_mode=false; drain();
    assert(imu_frames>900U && fsr_log_seq>1000U && lcd_draws>50U);
    assert(fsr_cal_state()==FSR_CAL_READY && calibration_state(0U)==GB_READY);
    assert(used==0U && log_dropped_lines()==0U && imu_dropped==0U);
    assert(!(UCSR0B & (1 << TXEN0)) && (UCSR0B & (1 << RXEN0)));
    walk(12000); walk(13000);
    assert(gait_status(0U)->cycles==1U && used==0U);
    runtime_mode_command('p',14000); runtime_mode_command('l',14001);
    assert(calibration_state(0U)==GB_READY && fsr_cal_state()==FSR_CAL_READY);
    assert(gait_status(0U)->cycles==1U);
}

static void test_modes(void)
{
    runtime_mode_initialize();
    assert(!runtime_mode_pc());
    log_begin_line(); log_uint32(UINT32_MAX); log_send_line(); drain();
    assert(used==0U && log_dropped_lines()==0U);
    walk(0); walk(1000);
    uint16_t cycles=gait_status(0U)->cycles;
    assert(cycles==1U);
    runtime_mode_command('p',1200); assert(runtime_mode_pc()); drain(); clear_output();
    runtime_mode_command('h',4000); runtime_mode_service(6999); assert(runtime_mode_pc());
    runtime_mode_service(7000); assert(!runtime_mode_pc());
    assert(gait_status(0U)->cycles==cycles);
    runtime_mode_command('h',7010); assert(!runtime_mode_pc());
    runtime_mode_command('p',UINT32_MAX-1000U);
    runtime_mode_service(1998U); assert(runtime_mode_pc());
    runtime_mode_service(1999U); assert(!runtime_mode_pc());
    ui_initialize();
    for (int i=0;i<4;++i) ui_button(BUTTON_A_SHORT,0); /* Mode page */
    ui_button(BUTTON_B_SHORT,0); assert(runtime_mode_pc());
    ui_button(BUTTON_B_LONG,0); assert(!runtime_mode_pc());
    /* Turning TX off discards queued output, while stats/calibration remain. */
    runtime_mode_command('p',10); log_begin_line(); LOG_TEXT("stale"); log_send_line();
    runtime_mode_command('l',11); clear_output(); drain(); assert(used==0U);
    assert(gait_status(0U)->cycles==cycles);
}

#ifdef IMU_PCA9546A
static void test_dual_imu(void)
{
    runtime_mode_initialize(); motor_cue_init(); ui_initialize();
    imu_frame_t frame = sample(1U, 0U);
    process_imu_frame(0U, &frame);
    frame.io_error = IO_ADDR_NACK;
    process_imu_frame(1U, &frame);
    render_ui();
    assert_lcd_text(2, 2, 1, ">I0 OK");
    assert_lcd_text(50, 2, 1, " I1 ERR");

    for (uint8_t i = 0; i < 8U; ++i) ui_button(BUTTON_A_SHORT, clock_ms);
    uint32_t start = clock_ms;
    frame = sample(2U, start - 10U);
    process_imu_frame(0U, &frame);
    process_imu_frame(1U, &frame);
    ui_button(BUTTON_B_SHORT, start);
    assert(calibration_state(0U) == GB_IDLE && calibration_state(1U) == GB_SETTLE);
    assert(!runtime_mode_pc() && !app_set_cadence(100));
    app_command('c', start);
    for (uint32_t elapsed = 0U, seq = 3U; elapsed <= 8000U; elapsed += 10U, ++seq) {
        frame = sample(seq, start + elapsed);
        process_imu_frame(0U, &frame);
        frame.gyro_raw[0] = 40;
        process_imu_frame(1U, &frame);
        calibration_service(frame.t_read_ms);
    }
    assert(calibration_state(0U) == GB_READY && calibration_state(1U) == GB_READY);
    assert(calibration_bias_centi_dps(0U, 0U) == 35);
    assert(calibration_bias_centi_dps(1U, 0U) == 140);
    clock_ms = start + 8002U;
    render_ui();
    assert_lcd_text(2, 2, 1, " I0 OK+");
    assert_lcd_text(50, 2, 1, ">I1 OK+");
    assert_lcd_text(4, 27, 2, "Ready");
    assert_lcd_text(4, 58, 1, "Bias 1.40");
    assert(used == 0U);

    ui_button(BUTTON_B_SHORT, clock_ms);
    frame.io_error = IO_ADDR_NACK;
    process_imu_frame(1U, &frame);
    assert(calibration_state(0U) == GB_READY && calibration_state(1U) == GB_FAILED);
    render_ui();
    assert_lcd_text(50, 2, 1, ">I1 ERR");

    app_command('p', clock_ms);
    gait_reset(0U);
    gait_reset(1U);
    walk_channel(1U, clock_ms);
    walk_channel(1U, clock_ms + 1000U);
    assert(gait_status(0U)->cycles == 0U && gait_status(1U)->cycles == 1U);
    assert(strstr(output, "P1,"));
}
#endif

int main(int argc, char **argv)
{
    assert(argc==2); uart_log_initialize(); log_set_enabled(true);
    if (!strcmp(argv[1],"format")) test_format();
    else if (!strcmp(argv[1],"uart_rx")) test_uart_rx();
    else if (!strcmp(argv[1],"fsr")) test_fsr();
    else if (!strcmp(argv[1],"calibration")) test_calibration();
    else if (!strcmp(argv[1],"gait")) test_gait();
    else if (!strcmp(argv[1],"commands")) test_commands();
    else if (!strcmp(argv[1],"congestion")) test_congestion();
    else if (!strcmp(argv[1],"offline")) test_offline();
    else if (!strcmp(argv[1],"modes")) test_modes();
    else if (!strcmp(argv[1],"pacing_timer")) test_pacing_timer();
    else if (!strcmp(argv[1],"pacing_ui")) test_pacing_ui();
#ifdef IMU_PCA9546A
    else if (!strcmp(argv[1],"dual_imu")) test_dual_imu();
#endif
    else return 2;
    puts("PASS"); return 0;
}
