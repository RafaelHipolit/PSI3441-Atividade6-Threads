#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>

// LEDs e Botão
#define LED_C_NODE DT_ALIAS(led1)
#define BUTTON_NODE DT_NODELABEL(user_button_0)

static const struct gpio_dt_spec ledc = GPIO_DT_SPEC_GET(LED_C_NODE, gpios);
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(BUTTON_NODE, gpios); //pino PTA16
static struct gpio_callback button_cb_data;

// Variáveis para o Debounce
static uint32_t last_time = 0;
#define DEBOUNCE_TIMEOUT_MS 100

// ISR - Toggle LED
void button_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
    uint32_t now = k_uptime_get_32(); // Obtém o tempo atual em milissegundos

    // Se o tempo decorrido desde o último clique for maior que o timeout, aceitamos o evento
    if ((now - last_time) > DEBOUNCE_TIMEOUT_MS) {
        gpio_pin_toggle_dt(&ledc);
        printk("borda de descida(tirei a tensao)\n");
        last_time = now; // Atualiza o marcador do último clique válido
    }
    
}

void mainButton(void)
{
    // Configurar LED e botão com pull-up
    gpio_pin_configure_dt(&ledc, GPIO_OUTPUT_INACTIVE);
    gpio_pin_configure_dt(&button, GPIO_INPUT | GPIO_PULL_UP);
    
    // Configurar interrupção na borda de descida
    gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_FALLING);
    gpio_init_callback(&button_cb_data, button_isr, BIT(button.pin));
    gpio_add_callback(button.port, &button_cb_data);
    
    // Main dorme
    while (1) {
        k_sleep(K_FOREVER);
    }
}