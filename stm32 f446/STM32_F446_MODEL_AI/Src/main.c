#include <stdint.h>
#include <string.h>
#include <stm32f446xx.h>
#include <stdio.h>
#include "main.h"
#include "gpio.h"
#include "usart.h"
#include "timer.h"
#include "util.h"

#include "network.h"
#include "test_images.h"

/*
 * Benchmark IA sur plusieurs frequences, dans un seul programme.
 * Le programme passe chaque frequence de la liste, lance le benchmark,
 * puis affiche un tableau de comparaison. Pas besoin de reflasher.
 *
 * Pour ajouter ou enlever une frequence : modifie le tableau "freqs" plus bas.
 * Frequences possibles : 16, 42, 84, 168, 180 (MHz).
 */

#define NB_REPETITIONS  10U
#define BAUDRATE        115200UL        /* doit etre le meme que dans ton USART2_Init */
#define HSI_HZ          16000000UL

static uint32_t cpu_freq_hz = HSI_HZ;   /* frequence actuelle du CPU */

/* ---------------- Ligne de declenchement PA8 (D7) pour l'oscilloscope ---------------- */
void TRIGGER_Init(void)
{
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
	GPIOA->MODER &= ~(3U << (8 * 2));
	GPIOA->MODER |=  (1U << (8 * 2));      /* sortie */
	GPIOA->OSPEEDR |= (3U << (8 * 2));     /* vitesse haute */
	GPIOA->BSRR = 1U << (8 + 16);          /* a 0 */
}

#define TRIGGER_HIGH()  (GPIOA->BSRR = 1U << 8)
#define TRIGGER_LOW()   (GPIOA->BSRR = 1U << (8 + 16))

/* ---------------- Compteur de cycles DWT ---------------- */
void CYCLES_Init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t DWT_CyclesToUs(uint32_t cycles)
{
	return (uint32_t)(((uint64_t)cycles * 1000000ULL) / cpu_freq_hz);
}

/* Attente en ms avec le DWT (ne depend pas du SysTick) */
void CYCLES_DelayMs(uint32_t ms)
{
	uint32_t start = DWT->CYCCNT;
	uint32_t wait = (cpu_freq_hz / 1000U) * ms;
	while ((DWT->CYCCNT - start) < wait) {}
}

/* ---------------- Horloge en registres ---------------- */

/* Attend que l'UART ait fini d'envoyer, puis change son baud rate */
static void UART2_SetBaud(uint32_t pclk1_hz)
{
	while (!(USART2->SR & USART_SR_TC)) {}
	USART2->CR1 &= ~USART_CR1_UE;
	USART2->BRR = (pclk1_hz + BAUDRATE / 2U) / BAUDRATE;   /* OVER8 = 0 */
	USART2->CR1 |= USART_CR1_UE;
}

/* Revient sur le HSI 16 MHz, PLL et over-drive coupes */
static void CLOCK_SetHSI(void)
{
	while (!(USART2->SR & USART_SR_TC)) {}

	/* Latence max avant tout changement (toujours sur) */
	FLASH->ACR = FLASH_ACR_LATENCY_5WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
	while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_5WS) {}

	RCC->CR |= RCC_CR_HSION;
	while (!(RCC->CR & RCC_CR_HSIRDY)) {}

	/* SYSCLK = HSI */
	RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
	while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {}

	/* Bus sans division */
	RCC->CFGR &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);

	/* Coupe l'over-drive puis la PLL */
	PWR->CR &= ~(PWR_CR_ODSWEN | PWR_CR_ODEN);
	RCC->CR &= ~RCC_CR_PLLON;
	while (RCC->CR & RCC_CR_PLLRDY) {}

	/* 0 etat d'attente a 16 MHz */
	FLASH->ACR = FLASH_ACR_LATENCY_0WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;

	cpu_freq_hz = HSI_HZ;
	UART2_SetBaud(HSI_HZ);
}

/*
 * Regle le CPU a freq_mhz (16, 42, 84, 168 ou 180) a partir du HSI.
 * PLL : VCO in = 16 / M(16) = 1 MHz, VCO out = N MHz, SYSCLK = N / P.
 * Renvoie 0 si OK, -1 si frequence non prevue.
 */
int CLOCK_Set(uint32_t freq_mhz)
{
	uint32_t n, p_bits, latency, ppre1, ppre2, pclk1_hz;

	switch (freq_mhz) {
	/*                N     P (bits: 0=/2 1=/4 3=/8)  flash     APB1 (max 45)          APB2 (max 90)        */
	case 16:  CLOCK_SetHSI(); return 0;
	case 42:  n = 336; p_bits = 3; latency = FLASH_ACR_LATENCY_1WS; ppre1 = RCC_CFGR_PPRE1_DIV1; ppre2 = RCC_CFGR_PPRE2_DIV1; pclk1_hz = 42000000U; break;
	case 84:  n = 336; p_bits = 1; latency = FLASH_ACR_LATENCY_2WS; ppre1 = RCC_CFGR_PPRE1_DIV2; ppre2 = RCC_CFGR_PPRE2_DIV1; pclk1_hz = 42000000U; break;
	case 168: n = 336; p_bits = 0; latency = FLASH_ACR_LATENCY_5WS; ppre1 = RCC_CFGR_PPRE1_DIV4; ppre2 = RCC_CFGR_PPRE2_DIV2; pclk1_hz = 42000000U; break;
	case 180: n = 360; p_bits = 0; latency = FLASH_ACR_LATENCY_5WS; ppre1 = RCC_CFGR_PPRE1_DIV4; ppre2 = RCC_CFGR_PPRE2_DIV2; pclk1_hz = 45000000U; break;
	default:  return -1;
	}

	/* 1. On repart toujours du HSI, PLL coupee */
	CLOCK_SetHSI();

	/* 2. Latence flash max pendant le changement */
	FLASH->ACR = FLASH_ACR_LATENCY_5WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
	while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_5WS) {}

	/* 3. Regulateur en echelle 1 */
	RCC->APB1ENR |= RCC_APB1ENR_PWREN;
	(void)RCC->APB1ENR;
	PWR->CR |= PWR_CR_VOS;

	/* 4. PLL : source HSI, M = 16, N, P, Q = 7, R = 2 */
	RCC->PLLCFGR = (16U    << RCC_PLLCFGR_PLLM_Pos)
	             | (n      << RCC_PLLCFGR_PLLN_Pos)
	             | (p_bits << RCC_PLLCFGR_PLLP_Pos)
	             | (7U     << RCC_PLLCFGR_PLLQ_Pos)
	             | (2U     << RCC_PLLCFGR_PLLR_Pos);      /* PLLSRC = 0 : HSI */
	RCC->CR |= RCC_CR_PLLON;
	while (!(RCC->CR & RCC_CR_PLLRDY)) {}

	/* 5. Over-drive, seulement pour 180 MHz */
	if (freq_mhz == 180) {
		PWR->CR |= PWR_CR_ODEN;
		while (!(PWR->CSR & PWR_CSR_ODRDY)) {}
		PWR->CR |= PWR_CR_ODSWEN;
		while (!(PWR->CSR & PWR_CSR_ODSWRDY)) {}
	}

	/* 6. Diviseurs des bus (AHB /1) */
	RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2))
	          | RCC_CFGR_HPRE_DIV1 | ppre1 | ppre2;

	/* 7. Bascule sur la PLL */
	RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
	while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}

	/* 8. Latence flash adaptee a la frequence */
	FLASH->ACR = latency | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;

	/* 9. Mise a jour de la frequence et du baud rate */
	cpu_freq_hz = freq_mhz * 1000000U;
	UART2_SetBaud(pclk1_hz);
	return 0;
}

/* ---------------- Reseau de neurones (X-CUBE-AI, nouvelle API "stai") ---------------- */
__attribute__((aligned(32))) static stai_network network[STAI_NETWORK_CONTEXT_SIZE];
__attribute__((aligned(32))) static uint8_t activations[STAI_NETWORK_ACTIVATIONS_SIZE_BYTES];
static stai_ptr ai_input[STAI_NETWORK_IN_NUM];
static stai_ptr ai_output[STAI_NETWORK_OUT_NUM];

int AI_Init(void)
{
	stai_return_code ret;
	stai_size n;
	const stai_ptr acts[] = { (stai_ptr)activations };

	RCC->AHB1ENR |= RCC_AHB1ENR_CRCEN;     /* exige par la bibliotheque X-CUBE-AI */

	ret = stai_runtime_init();
	if (ret != STAI_SUCCESS) { printf("Erreur stai_runtime_init : %d\r\n", (int)ret); return -1; }

	ret = stai_network_init(network);
	if (ret != STAI_SUCCESS) { printf("Erreur stai_network_init : %d\r\n", (int)ret); return -1; }

	ret = stai_network_set_activations(network, acts, STAI_NETWORK_ACTIVATIONS_NUM);
	if (ret != STAI_SUCCESS) { printf("Erreur set_activations : %d\r\n", (int)ret); return -1; }

	ret = stai_network_get_inputs(network, ai_input, &n);
	if (ret != STAI_SUCCESS) { printf("Erreur get_inputs : %d\r\n", (int)ret); return -1; }
	ret = stai_network_get_outputs(network, ai_output, &n);
	if (ret != STAI_SUCCESS) { printf("Erreur get_outputs : %d\r\n", (int)ret); return -1; }

	printf("IA prete : %lu octets d'activations\r\n",
	       (unsigned long)STAI_NETWORK_ACTIVATIONS_SIZE_BYTES);
	return 0;
}

/* Lance une inference sur une image, renvoie la classe predite (ou -1) */
int AI_Run(const int8_t *image, uint32_t *cycles)
{
	memcpy((void *)ai_input[0], image, TAILLE_IMAGE);

	DWT->CYCCNT = 0;
	TRIGGER_HIGH();
	stai_return_code ret = stai_network_run(network, STAI_MODE_SYNC);
	TRIGGER_LOW();
	*cycles = DWT->CYCCNT;

	if (ret != STAI_SUCCESS) {
		printf("Erreur inference : %d\r\n", (int)ret);
		return -1;
	}

	const int8_t *scores = (const int8_t *)ai_output[0];
	int best = 0;
	for (int i = 1; i < NB_CLASSES; i++) {
		if (scores[i] > scores[best]) best = i;
	}
	return best;
}

/* ---------------- Benchmark ---------------- */
typedef struct {
	uint32_t freq_mhz;
	uint32_t ok;          /* bonnes reponses */
	uint32_t cycles;      /* cycles moyens par inference */
	uint32_t us;          /* temps moyen par inference */
} Resultat;

/* Passe toutes les images de test ; detail = 1 pour afficher chaque image */
Resultat AI_Benchmark(int detail)
{
	Resultat r = { cpu_freq_hz / 1000000U, 0, 0, 0 };
	uint64_t total = 0;

	for (uint32_t i = 0; i < NB_IMAGES_TEST; i++) {
		uint32_t cycles = 0;
		int pred = -1;

		for (uint32_t k = 0; k < NB_REPETITIONS; k++) {
			pred = AI_Run(images_test[i], &cycles);
			total += cycles;
		}

		int vrai = etiquettes_test[i];
		if (pred == vrai) r.ok++;

		if (detail) {
			printf("[%2lu] vrai=%-12s predit=%-12s %s %8lu cycles\r\n",
			       (unsigned long)i, noms_classes[vrai],
			       (pred >= 0) ? noms_classes[pred] : "erreur",
			       (pred == vrai) ? "OK " : "NON", (unsigned long)cycles);
		}
	}

	r.cycles = (uint32_t)(total / (NB_IMAGES_TEST * NB_REPETITIONS));
	r.us = DWT_CyclesToUs(r.cycles);
	return r;
}

int main(void)
{
	/* Frequences a comparer (en MHz) */
	const uint32_t freqs[] = { 16, 42, 84, 168, 180 };
	const uint32_t nb_freqs = sizeof(freqs) / sizeof(freqs[0]);
	Resultat res[sizeof(freqs) / sizeof(freqs[0])];

	FPU_Init();
	GPIO_Init();
	USART2_Init();
	SYSTICK_Init();
	TRIGGER_Init();
	CYCLES_Init();

	printf("\r\n=== Benchmark IA STM32F446 multi-frequences ===\r\n");

	if (AI_Init() != 0) {
		while (1) {                     /* erreur : la LED clignote vite */
			SYSTICK_Delay(100);
			GPIOA->ODR ^= 1 << 5;
		}
	}

	while (1) {
		/* SysTick coupe pendant les mesures : pas d'interruption pendant l'inference,
		   et son reglage reste valable quand on revient a 16 MHz */
		uint32_t systick_ctrl = SysTick->CTRL;
		SysTick->CTRL = 0;

		for (uint32_t f = 0; f < nb_freqs; f++) {
			if (CLOCK_Set(freqs[f]) != 0) {
				printf("Frequence %lu MHz non prevue\r\n", (unsigned long)freqs[f]);
				res[f].freq_mhz = 0;
				continue;
			}
			printf("\r\n--- %lu MHz ---\r\n", (unsigned long)freqs[f]);
			GPIOA->ODR ^= 1 << 5;
			res[f] = AI_Benchmark(f == 0);      /* detail image par image seulement a 16 MHz */
			printf("%lu/%u justes, %lu cycles, %lu us par inference\r\n",
			       (unsigned long)res[f].ok, NB_IMAGES_TEST,
			       (unsigned long)res[f].cycles, (unsigned long)res[f].us);
			CYCLES_DelayMs(200);
		}

		/* Retour a 16 MHz, comme au demarrage */
		CLOCK_SetHSI();
		SysTick->VAL = 0;
		SysTick->CTRL = systick_ctrl;

		/* Tableau de comparaison */
		printf("\r\n============ COMPARAISON ============\r\n");
		printf(" Freq (MHz) |   Cycles  | Temps (us) | Justes | Acceleration\r\n");
		printf("------------+-----------+------------+--------+-------------\r\n");
		for (uint32_t f = 0; f < nb_freqs; f++) {
			if (res[f].freq_mhz == 0) continue;
			uint32_t x10 = (res[f].us > 0) ? (res[0].us * 10U) / res[f].us : 0;  /* x10 pour 1 decimale */
			printf(" %10lu | %9lu | %10lu | %3lu/%-2u | x%lu.%lu\r\n",
			       (unsigned long)res[f].freq_mhz, (unsigned long)res[f].cycles,
			       (unsigned long)res[f].us, (unsigned long)res[f].ok, NB_IMAGES_TEST,
			       (unsigned long)(x10 / 10U), (unsigned long)(x10 % 10U));
		}
		printf("=====================================\r\n");
		printf("(Acceleration par rapport a %lu MHz)\r\n\r\n", (unsigned long)res[0].freq_mhz);

		SYSTICK_Delay(5000);
	}
}
