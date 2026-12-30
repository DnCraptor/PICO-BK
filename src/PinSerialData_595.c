#include <stdio.h>
#include "hardware/clocks.h"
#include "hardware/pwm.h"
#include "hardware/timer.h"
#include "pico/platform.h"
#include "PinSerialData_595.h"

// 74HC595 at 3.3 V: keep the shift clock below this
#define MAX_595_HZ 30000000

static bool ts_595_enabled = false;
static uint32_t wait_nops = 0;

static void PWM_init_pin(uint pinN){
    gpio_set_function(pinN, GPIO_FUNC_PWM);
    uint slice_num = pwm_gpio_to_slice_num(pinN);
	//printf("595 slice_num:%d\n",slice_num);
	pwm_config c_pwm=pwm_get_default_config();
	pwm_config_set_clkdiv(&c_pwm,clock_get_hz(clk_sys)/(4.0*1750000));
	pwm_config_set_wrap(&c_pwm,3);//MAX PWM value
	pwm_init(slice_num,&c_pwm,true);
}

static void PWM_deinit_pin(uint pinN){
	if(gpio_get_function(pinN)==GPIO_FUNC_PWM){
    	uint slice_num = pwm_gpio_to_slice_num(pinN);
		//printf("595 deslice_num:%d\n",slice_num);
		pwm_set_enabled (slice_num, false);
		pwm_config c_pwm=pwm_get_default_config();
		pwm_init(slice_num,&c_pwm,false);
		gpio_deinit(pinN);
	}
}

void Init_PWM_175(uint8_t tspin_mode){
	if(!ts_595_enabled) {
		//printf("Init 595\n");
		ts_595_enabled = true;
		switch (tspin_mode) {
			case TSPIN_MODE_GP21:
				PWM_init_pin(CLK_AY_PIN1);
				pwm_set_gpio_level(CLK_AY_PIN1, 2);
				break;
			case TSPIN_MODE_GP29:
				PWM_init_pin(CLK_AY_PIN2);
				pwm_set_gpio_level(CLK_AY_PIN2, 2);
				break;
			case TSPIN_MODE_BOTH:
				PWM_init_pin(CLK_AY_PIN1);
				pwm_set_gpio_level(CLK_AY_PIN1, 2);
				PWM_init_pin(CLK_AY_PIN2);
				pwm_set_gpio_level(CLK_AY_PIN2, 2);
				break;
		}
		gpio_init(CLK_595_PIN);
		gpio_set_dir(CLK_595_PIN,GPIO_OUT);
		gpio_init(DATA_595_PIN);
		gpio_set_dir(DATA_595_PIN,GPIO_OUT);
		gpio_init(LATCH_595_PIN);
		gpio_set_dir(LATCH_595_PIN,GPIO_OUT);
	}
}

void Deinit_PWM_175() {
	if(ts_595_enabled){
		//printf("DeInit 595\n");
		PWM_deinit_pin(CLK_AY_PIN1);
		PWM_deinit_pin(CLK_AY_PIN2);
		gpio_deinit(CLK_595_PIN);
		gpio_deinit(DATA_595_PIN);
		gpio_deinit(LATCH_595_PIN);
		ts_595_enabled=false;
	}
}

void Recalc_PWM_175(void) {
	if (!ts_595_enabled) return;
	const uint32_t hz = clock_get_hz(clk_sys);
	wait_nops = hz / (MAX_595_HZ * 5);
	if (gpio_get_function(CLK_AY_PIN1) == GPIO_FUNC_PWM)
		pwm_set_clkdiv(pwm_gpio_to_slice_num(CLK_AY_PIN1), hz / (4.0f * 1750000));
	if (gpio_get_function(CLK_AY_PIN2) == GPIO_FUNC_PWM)
		pwm_set_clkdiv(pwm_gpio_to_slice_num(CLK_AY_PIN2), hz / (4.0f * 1750000));
}

static __force_inline void wait_to_adjust(uint32_t n) {
	for (uint32_t i = 0; i < n; ++i) __asm volatile("nop");
}

// DATA changes together with the falling edge of CLK, so it has the whole
// low phase to settle and the whole high phase to hold.
void __not_in_flash_func(send_to_595)(uint16_t data) {
	const uint32_t n = wait_nops;
	for (int i = 0; i < 16; ++i) {
		gpio_put(CLK_595_PIN, 0);
		gpio_put(DATA_595_PIN, (0x8000 & data));
		data <<= 1;
		wait_to_adjust(n);
		gpio_put(CLK_595_PIN, 1);
		wait_to_adjust(n);
	}
	gpio_put(CLK_595_PIN, 0);
	gpio_put(LATCH_595_PIN, 1);
	wait_to_adjust(n);
	gpio_put(LATCH_595_PIN, 0);
}

uint16_t control_bits = 0;
volatile bool ts_595_busy = false;

void __not_in_flash_func(AY_to595Beep)(bool Beep){ 
	ts_595_begin();
	if (Beep) {send_to_595( HIGH(Beeper)) ;} else {send_to_595( LOW(Beeper));};
	ts_595_end();
};
