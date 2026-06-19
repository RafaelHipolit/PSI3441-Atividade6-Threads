#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/gpio.h>


//ADC
#define ADC_RESOLUTION      12
#define ADC_GAIN            ADC_GAIN_1
#define ADC_REFERENCE       ADC_REF_INTERNAL
#define ADC_ACQUISITION_TIME ADC_ACQ_TIME_DEFAULT
#define ADC_CHANNEL_ID      0  //Canal do ADC, veja a pinagem pino PTE 20
#define ADC_VREF_MV         3300

static int16_t sample_buffer;
static const struct device *adc_dev = DEVICE_DT_GET(DT_NODELABEL(adc0));

//accel
// Obter referência do dispositivo usando o nodelabel
static const struct device *const accel = DEVICE_DT_GET(DT_NODELABEL(mma8451q));


// 1. Definir o tamanho da pilha (stack)
#define STACK_SIZE 1024
// 2. Definir a prioridade (números menores = maior prioridade)
#define THREAD_PRIORITY 5

// 3. Criar a função que a thread vai executar
void thread_adc(void *p1, void *p2, void *p3)
{
    printk("Thread ADC iniciada\n");

    //ADC
    if (!device_is_ready(adc_dev)) {
        printk("ADC não está pronto\n");
        return;
    }

    struct adc_channel_cfg channel_cfg = {
        .gain = ADC_GAIN,
        .reference = ADC_REFERENCE,
        .acquisition_time = ADC_ACQUISITION_TIME,
        .channel_id = ADC_CHANNEL_ID,
        .differential = 0,
    };

    if (adc_channel_setup(adc_dev, &channel_cfg) != 0) {
        printk("Erro ao configurar canal ADC\n");
        return;
    }

    struct adc_sequence sequence = {
        .channels    = BIT(ADC_CHANNEL_ID),
        .buffer      = &sample_buffer,
        .buffer_size = sizeof(sample_buffer),
        .resolution  = ADC_RESOLUTION,
    };

   
    while (1) {
 
        //ADC
         int err = adc_read(adc_dev, &sequence);
        if (err != 0) {
            printk("Falha na leitura do ADC: %d\n", err);
        } else {
            int32_t mv = sample_buffer;
            adc_raw_to_millivolts(ADC_VREF_MV, ADC_GAIN, ADC_RESOLUTION, &mv);
            printk("ADC: %d (raw), %d mV\n", sample_buffer, mv);
        }

        //Wait
        k_sleep(K_MSEC(500));
    }

}

void thread_accel(void *p1, void *p2, void *p3){

    printk("Thread accel iniciada\n");

    struct sensor_value accel_x, accel_y, accel_z;
    int ret;
    uint32_t tempo_ms = 0;  // Contador de tempo em milissegundos

    // Verificar se o dispositivo está pronto
    if (!device_is_ready(accel)) {
        printk("ERRO: Acelerometro nao esta pronto!\n");
        return;
    }
    
    // Pequeno delay antes de começar a enviar dados
    k_sleep(K_MSEC(200));

    while (1) {
        // Solicitar leitura do sensor
        ret = sensor_sample_fetch(accel);
        if (ret) {
            printk("Erro ao ler sensor: %d\n", ret);
            k_sleep(K_MSEC(500));
            tempo_ms += 500;
            continue;
        }

        // Obter valores dos eixos X, Y e Z
        sensor_channel_get(accel, SENSOR_CHAN_ACCEL_X, &accel_x);
        sensor_channel_get(accel, SENSOR_CHAN_ACCEL_Y, &accel_y);
        sensor_channel_get(accel, SENSOR_CHAN_ACCEL_Z, &accel_z);

        // Formato: T: tempo_ms, X: valor, Y: valor, Z: valor
        printk("T: %u, X: %d.%06d, Y: %d.%06d, Z: %d.%06d\r\n", 
               tempo_ms,
               accel_x.val1, abs(accel_x.val2),
               accel_y.val1, abs(accel_y.val2),
               accel_z.val1, abs(accel_z.val2));

        k_sleep(K_MSEC(1000));
        tempo_ms += 1000;
    }
}

// 4. Macro que cria a thread automaticamente
K_THREAD_DEFINE(thread_adc_id, STACK_SIZE, thread_adc, NULL, NULL, NULL, THREAD_PRIORITY, 0, 0);
K_THREAD_DEFINE(thread_accel_id, STACK_SIZE, thread_accel, NULL, NULL, NULL, THREAD_PRIORITY-1, 0, 0);

// LEDs e Botão
#define LED_C_NODE DT_ALIAS(led1)
#define BUTTON_NODE DT_NODELABEL(user_button_0)

static const struct gpio_dt_spec ledc = GPIO_DT_SPEC_GET(LED_C_NODE, gpios);
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(BUTTON_NODE, gpios); //pino PTA16
static struct gpio_callback button_cb_data;

// Variáveis para o Debounce
static uint32_t last_time = 0;
#define DEBOUNCE_TIMEOUT_MS 100

//variavel para saber qual eh a thread ativa
static bool modo = 0;

// ISR - Toggle LED
void button_isr_thread(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
    uint32_t now = k_uptime_get_32(); // Obtém o tempo atual em milissegundos

    // Se o tempo decorrido desde o último clique for maior que o timeout, aceitamos o evento
    if ((now - last_time) > DEBOUNCE_TIMEOUT_MS) {
        gpio_pin_toggle_dt(&ledc);
        //printk("borda de descida(tirei a tensao)\n");
        last_time = now; // Atualiza o marcador do último clique válido

        if(modo){
            printk("thread accelerator suspended\n");
            k_thread_suspend(thread_accel_id);
            //k_thread_resume(thread_accel_id);
            modo = 0;
        }else{
            printk("thread accelerator resumed\n");
            //k_thread_suspend(thread_accel_id);
            k_thread_resume(thread_accel_id);
            modo = 1;
        }

    }
    
}


void main(void)
{
    // Configurar LED e botão com pull-up
    gpio_pin_configure_dt(&ledc, GPIO_OUTPUT_INACTIVE);
    gpio_pin_configure_dt(&button, GPIO_INPUT | GPIO_PULL_UP);
    
    // Configurar interrupção na borda de descida
    gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_FALLING);
    gpio_init_callback(&button_cb_data, button_isr_thread, BIT(button.pin));
    gpio_add_callback(button.port, &button_cb_data);

    k_thread_suspend(thread_accel_id);
    modo = 0;
    
    printk("iniciando thread ...\n");

    // Main dorme
    while (1) {
        k_sleep(K_FOREVER);
    }
}