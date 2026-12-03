/* host_server.c - the firmware's application layer running on a PC.
 *
 * Real firmware code:  amr_link.c, amr_proto.c, amr_power.c, adc_monitor.c
 * Replaced for the PC: tcp_server.h (POSIX sockets below), ethernetif (stub),
 *                      STM32 HAL + ADC3 (test/sim: behavioural STM32H747 ADC3 model)
 *
 * Lets anyone develop / test the PC side without the board:
 *     make -C test host_server && ./test/host_server --vext 11.1
 *     python PC/amr_client.py --ip 127.0.0.1 --port 55000 power
 *
 * Options (true values seen by the simulated ADC):
 *   --port N      TCP port (default 55000)
 *   --vext V      rail on Arduino A1 behind the divider   (default 5.00)
 *   --vdda V      analog supply / ADC reference            (default 3.30)
 *   --v3v3 V      +3V3 rail                                (default 3.30)
 *   --temp C      die temperature                          (default 35)
 *   --adc-fail    ADC conversions time out (fault path)
 *   --drain V/s   VEXT falls at this rate (low-battery path)
 */
#include "tcp_server.h"
#include "amr_link.h"
#include "amr_power.h"
#include "amr_config.h"
#include "sim_board.h"

#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>

static int lfd = -1, cfd = -1;
static tcp_server_handlers_t H;
static uint16_t g_port = 55000;     /* --port; replaces AMR_TCP_PORT on the PC */

/* ---- real-time HAL tick for the firmware code ---- */
uint32_t HAL_GetTick(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}
void HAL_Delay(uint32_t ms) { usleep((useconds_t)ms * 1000u); }

/* ---- tcp_server.h on POSIX sockets ---- */
int tcp_server_start(uint16_t port, const tcp_server_handlers_t *h)
{
    int one = 1;
    struct sockaddr_in a;

    (void)port;                     /* firmware asks for AMR_TCP_PORT; the PC uses --port */
    H = *h;
    lfd = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(g_port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(lfd, (void *)&a, sizeof a) || listen(lfd, 1)) return -1;
    return 0;
}
int  tcp_server_send(const uint8_t *d, uint16_t n) { return (cfd >= 0 && send(cfd, d, n, MSG_NOSIGNAL) == n) ? 0 : -1; }
int  tcp_server_is_connected(void) { return cfd >= 0; }
void tcp_server_kick(void) { if (cfd >= 0) { close(cfd); cfd = -1; H.on_disconnect(); } }

/* ---- application hooks: log so tests can see them ---- */
void amr_on_cmd_vel(float v, float w)   { printf("[fw] cmd_vel v=%.3f w=%.3f\n", v, w); fflush(stdout); }
void amr_on_comm_timeout(void)          { printf("[fw] COMM TIMEOUT -> motors stopped\n"); fflush(stdout); }
void amr_on_estop(uint8_t e)            { printf("[fw] estop %s\n", e ? "ENGAGED" : "released"); fflush(stdout); }
void amr_on_client(uint8_t c)           { printf("[fw] client %s\n", c ? "connected" : "disconnected"); fflush(stdout); }
void amr_on_low_voltage(float v)        { printf("[fw] LOW VOLTAGE %.3f V\n", (double)v); fflush(stdout); }

static double argd(int argc, char **argv, const char *name, double def)
{
    for (int i = 1; i < argc - 1; i++) if (!strcmp(argv[i], name)) return atof(argv[i + 1]);
    return def;
}
static int argflag(int argc, char **argv, const char *name)
{
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], name)) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    double   drain = argd(argc, argv, "--drain", 0.0);

    signal(SIGPIPE, SIG_IGN);
    g_port = (uint16_t)argd(argc, argv, "--port", 55000);

    /* simulated board */
    sim_reset();
    sim.vdda           = argd(argc, argv, "--vdda", 3.30);
    sim.v3v3           = argd(argc, argv, "--v3v3", 3.30);
    sim.vrail          = argd(argc, argv, "--vext", 5.00);
    sim.temp_c         = argd(argc, argv, "--temp", 35.0);
    sim.rtop           = ADCMON_RTOP_OHMS;
    sim.rbot           = ADCMON_RBOT_OHMS;
    sim.noise_lsb_rms  = 6.0;
    sim.pf10_connected = 1;

    if (amr_power_init() != 0) printf("[fw] power monitor init FAILED\n");
    if (argflag(argc, argv, "--adc-fail")) sim.fail_poll_at = sim.conversions + 1;

    if (amr_link_init() != 0) { perror("start"); return 1; }
    printf("[fw] host server on 127.0.0.1:%u  (sim: VEXT=%.2f V, VDDA=%.2f V%s)\n",
           g_port, sim.vrail, sim.vdda, sim.fail_poll_at ? ", ADC FAULT" : "");
    fflush(stdout);

    uint32_t last = HAL_GetTick();
    for (;;) {
        fd_set rs;
        struct timeval tv = { 0, 2000 };
        FD_ZERO(&rs);
        FD_SET(lfd, &rs);
        if (cfd >= 0) FD_SET(cfd, &rs);
        select((cfd > lfd ? cfd : lfd) + 1, &rs, 0, 0, &tv);

        if (FD_ISSET(lfd, &rs)) {
            int n = accept(lfd, 0, 0), one = 1;
            setsockopt(n, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            if (cfd >= 0) tcp_server_kick();
            cfd = n;
            H.on_connect(0, 0);
        }
        if (cfd >= 0 && FD_ISSET(cfd, &rs)) {
            uint8_t b[1500];
            ssize_t n = recv(cfd, b, sizeof b, 0);
            if (n <= 0) tcp_server_kick(); else H.on_data(b, (uint16_t)n);
        }

        uint32_t now = HAL_GetTick();
        if (drain > 0.0) sim.vrail -= drain * (now - last) / 1000.0;
        last = now;

        amr_power_process(now);
        amr_link_process(now);
    }
}
