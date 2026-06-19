// ============================================================
//   RAILWAY RESERVATION SYSTEM
//   OS Project — Ubuntu | POSIX Threads | Mutex | Semaphore
// ============================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>

// ─── CONSTANTS ───────────────────────────────────────────────
#define MAX_SEATS        20
#define MAX_TRAINS        3
#define MAX_USERS        10
#define MAX_NAME_LEN     50
#define MAX_BOOKINGS    100

// ─── COLOR CODES (for pretty terminal output) ────────────────
#define RED     "\033[1;31m"
#define GREEN   "\033[1;32m"
#define YELLOW  "\033[1;33m"
#define BLUE    "\033[1;34m"
#define CYAN    "\033[1;36m"
#define RESET   "\033[0m"

// ─── DATA STRUCTURES ─────────────────────────────────────────

typedef struct {
    int  seat_number;
    int  is_booked;          // 0 = available, 1 = booked
    char passenger_name[MAX_NAME_LEN];
    char booking_id[20];
} Seat;

typedef struct {
    int   train_id;
    char  train_name[50];
    char  source[30];
    char  destination[30];
    char  departure_time[10];
    int   total_seats;
    int   available_seats;
    Seat  seats[MAX_SEATS];
    pthread_mutex_t train_mutex;   // One mutex per train
} Train;

typedef struct {
    int  user_id;
    char name[MAX_NAME_LEN];
    int  train_id;
    int  seat_number;         // -1 = cancel request
    int  action;              // 0=book, 1=cancel, 2=check
} UserRequest;

typedef struct {
    char booking_id[20];
    char passenger_name[MAX_NAME_LEN];
    int  train_id;
    int  seat_number;
    int  is_active;
} BookingRecord;

// ─── GLOBAL VARIABLES ────────────────────────────────────────
Train        trains[MAX_TRAINS];
BookingRecord booking_log[MAX_BOOKINGS];
int          total_bookings = 0;

pthread_mutex_t log_mutex     = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t display_mutex = PTHREAD_MUTEX_INITIALIZER;
sem_t           booking_sem;   // Max concurrent booking threads

// ─── UTILITY: Generate Booking ID ────────────────────────────
void generate_booking_id(char *buf, int user_id, int train_id, int seat) {
    sprintf(buf, "TKT%02d%02d%02d%ld", user_id, train_id, seat, time(NULL) % 1000);
}

// ─── INITIALIZE TRAINS ───────────────────────────────────────
void init_trains() {
    // Train 1
    trains[0].train_id = 1;
    strcpy(trains[0].train_name,    "Green Express");
    strcpy(trains[0].source,        "Lahore");
    strcpy(trains[0].destination,   "Karachi");
    strcpy(trains[0].departure_time,"08:00");
    trains[0].total_seats     = MAX_SEATS;
    trains[0].available_seats = MAX_SEATS;
    pthread_mutex_init(&trains[0].train_mutex, NULL);

    // Train 2
    trains[1].train_id = 2;
    strcpy(trains[1].train_name,    "Khyber Mail");
    strcpy(trains[1].source,        "Islamabad");
    strcpy(trains[1].destination,   "Peshawar");
    strcpy(trains[1].departure_time,"10:30");
    trains[1].total_seats     = MAX_SEATS;
    trains[1].available_seats = MAX_SEATS;
    pthread_mutex_init(&trains[1].train_mutex, NULL);

    // Train 3
    trains[2].train_id = 3;
    strcpy(trains[2].train_name,    "Awam Express");
    strcpy(trains[2].source,        "Multan");
    strcpy(trains[2].destination,   "Quetta");
    strcpy(trains[2].departure_time,"14:00");
    trains[2].total_seats     = MAX_SEATS;
    trains[2].available_seats = MAX_SEATS;
    pthread_mutex_init(&trains[2].train_mutex, NULL);

    // Mark all seats as available
    for (int t = 0; t < MAX_TRAINS; t++)
        for (int s = 0; s < MAX_SEATS; s++) {
            trains[t].seats[s].seat_number = s + 1;
            trains[t].seats[s].is_booked   = 0;
            strcpy(trains[t].seats[s].passenger_name, "");
            strcpy(trains[t].seats[s].booking_id, "");
        }
}

// ─── DISPLAY: Train Info ──────────────────────────────────────
void display_train_info(int t_idx) {
    Train *t = &trains[t_idx];
    printf(CYAN "\n  Train %d: %-18s" RESET, t->train_id, t->train_name);
    printf("  %s → %s  |  Dep: %s  |  ", t->source, t->destination, t->departure_time);
    if (t->available_seats > 5)
        printf(GREEN "Seats: %d/%d" RESET, t->available_seats, t->total_seats);
    else if (t->available_seats > 0)
        printf(YELLOW "Seats: %d/%d" RESET, t->available_seats, t->total_seats);
    else
        printf(RED "FULL" RESET);
    printf("\n");
}

// ─── DISPLAY: Seat Map ────────────────────────────────────────
void display_seat_map(int train_id) {
    int t = train_id - 1;
    pthread_mutex_lock(&trains[t].train_mutex);

    printf(BLUE "\n  ┌─── Seat Map: %s ───────────────────────┐\n" RESET,
           trains[t].train_name);
    printf("  │  ");
    for (int s = 0; s < MAX_SEATS; s++) {
        if (trains[t].seats[s].is_booked)
            printf(RED "[%2d]" RESET, s + 1);
        else
            printf(GREEN "[%2d]" RESET, s + 1);
        if ((s + 1) % 5 == 0) printf("\n  │  ");
    }
    printf("\n");
    printf("  │  " GREEN "[##]" RESET " = Available    " RED "[##]" RESET " = Booked\n");
    printf(BLUE "  └──────────────────────────────────────────┘\n" RESET);

    pthread_mutex_unlock(&trains[t].train_mutex);
}

// ─── THREAD FUNCTION: Book a Seat ────────────────────────────
void *book_seat(void *arg) {
    UserRequest *req = (UserRequest *)arg;
    int t = req->train_id - 1;
    int seat_idx = req->seat_number - 1;

    // Semaphore: limit concurrent access
    sem_wait(&booking_sem);

    // Simulate network/processing delay
    usleep((rand() % 300 + 100) * 1000);

    // Lock THIS train's mutex
    pthread_mutex_lock(&trains[t].train_mutex);

    pthread_mutex_lock(&display_mutex);
    printf(YELLOW "\n  [Thread %d] " RESET "%s attempting to book Seat %d on %s...\n",
           req->user_id, req->name, req->seat_number, trains[t].train_name);
    pthread_mutex_unlock(&display_mutex);

    int result = 0; // 0=fail, 1=success
    char bk_id[20] = "";

    if (trains[t].available_seats <= 0) {
        pthread_mutex_lock(&display_mutex);
        printf(RED "  [Thread %d] FAILED — Train is fully booked!\n" RESET, req->user_id);
        pthread_mutex_unlock(&display_mutex);
    } else if (trains[t].seats[seat_idx].is_booked) {
        pthread_mutex_lock(&display_mutex);
        printf(RED "  [Thread %d] FAILED — Seat %d already booked by %s!\n" RESET,
               req->user_id, req->seat_number,
               trains[t].seats[seat_idx].passenger_name);
        pthread_mutex_unlock(&display_mutex);
    } else {
        // ✅ Book the seat
        trains[t].seats[seat_idx].is_booked = 1;
        strncpy(trains[t].seats[seat_idx].passenger_name, req->name, MAX_NAME_LEN);
        generate_booking_id(bk_id, req->user_id, req->train_id, req->seat_number);
        strcpy(trains[t].seats[seat_idx].booking_id, bk_id);
        trains[t].available_seats--;
        result = 1;

        // Log the booking
        pthread_mutex_lock(&log_mutex);
        if (total_bookings < MAX_BOOKINGS) {
            strcpy(booking_log[total_bookings].booking_id,      bk_id);
            strcpy(booking_log[total_bookings].passenger_name,  req->name);
            booking_log[total_bookings].train_id    = req->train_id;
            booking_log[total_bookings].seat_number = req->seat_number;
            booking_log[total_bookings].is_active   = 1;
            total_bookings++;
        }
        pthread_mutex_unlock(&log_mutex);

        pthread_mutex_lock(&display_mutex);
        printf(GREEN "  [Thread %d] SUCCESS — %s booked Seat %d | ID: %s\n" RESET,
               req->user_id, req->name, req->seat_number, bk_id);
        pthread_mutex_unlock(&display_mutex);
    }

    pthread_mutex_unlock(&trains[t].train_mutex);
    sem_post(&booking_sem);   // Release semaphore slot

    return NULL;
}

// ─── THREAD FUNCTION: Cancel a Booking ───────────────────────
void *cancel_booking(void *arg) {
    UserRequest *req = (UserRequest *)arg;
    int t = req->train_id - 1;
    int seat_idx = req->seat_number - 1;

    sem_wait(&booking_sem);
    usleep((rand() % 200 + 50) * 1000);

    pthread_mutex_lock(&trains[t].train_mutex);

    pthread_mutex_lock(&display_mutex);
    printf(YELLOW "\n  [Thread %d] " RESET "%s cancelling Seat %d on %s...\n",
           req->user_id, req->name, req->seat_number, trains[t].train_name);
    pthread_mutex_unlock(&display_mutex);

    if (!trains[t].seats[seat_idx].is_booked) {
        pthread_mutex_lock(&display_mutex);
        printf(RED "  [Thread %d] FAILED — Seat %d is not booked!\n" RESET,
               req->user_id, req->seat_number);
        pthread_mutex_unlock(&display_mutex);
    } else if (strcmp(trains[t].seats[seat_idx].passenger_name, req->name) != 0) {
        pthread_mutex_lock(&display_mutex);
        printf(RED "  [Thread %d] FAILED — Name mismatch! Seat belongs to %s\n" RESET,
               req->user_id, trains[t].seats[seat_idx].passenger_name);
        pthread_mutex_unlock(&display_mutex);
    } else {
        // Cancel
        char old_id[20];
        strcpy(old_id, trains[t].seats[seat_idx].booking_id);
        trains[t].seats[seat_idx].is_booked = 0;
        strcpy(trains[t].seats[seat_idx].passenger_name, "");
        strcpy(trains[t].seats[seat_idx].booking_id, "");
        trains[t].available_seats++;

        // Update log
        pthread_mutex_lock(&log_mutex);
        for (int i = 0; i < total_bookings; i++)
            if (strcmp(booking_log[i].booking_id, old_id) == 0)
                booking_log[i].is_active = 0;
        pthread_mutex_unlock(&log_mutex);

        pthread_mutex_lock(&display_mutex);
        printf(GREEN "  [Thread %d] CANCELLED — Seat %d freed for %s\n" RESET,
               req->user_id, req->seat_number, req->name);
        pthread_mutex_unlock(&display_mutex);
    }

    pthread_mutex_unlock(&trains[t].train_mutex);
    sem_post(&booking_sem);
    return NULL;
}

// ─── DISPLAY: All Bookings ────────────────────────────────────
void show_all_bookings() {
    pthread_mutex_lock(&log_mutex);
    printf(BLUE "\n  ╔══════════════════════════════════════════════════╗\n");
    printf(      "  ║           ALL BOOKING RECORDS                    ║\n");
    printf(      "  ╚══════════════════════════════════════════════════╝\n" RESET);
    printf("  %-15s %-20s %-10s %-6s %-8s\n",
           "Booking ID", "Passenger", "Train", "Seat", "Status");
    printf("  %-15s %-20s %-10s %-6s %-8s\n",
           "─────────────", "──────────────────", "────────", "────", "──────");

    int count = 0;
    for (int i = 0; i < total_bookings; i++) {
        printf("  %-15s %-20s %-10d %-6d ",
               booking_log[i].booking_id,
               booking_log[i].passenger_name,
               booking_log[i].train_id,
               booking_log[i].seat_number);
        if (booking_log[i].is_active)
            printf(GREEN "Active\n" RESET);
        else
            printf(RED "Cancelled\n" RESET);
        count++;
    }
    if (count == 0)
        printf("  (No bookings yet)\n");
    pthread_mutex_unlock(&log_mutex);
}

// ─── DEMO: Concurrent Booking (shows thread safety) ──────────
void run_concurrent_demo() {
    printf(CYAN "\n  ══════════════════════════════════════════════════\n");
    printf(      "   DEMO: 6 Users Booking Concurrently (Thread Safety)\n");
    printf(      "  ══════════════════════════════════════════════════\n" RESET);

    pthread_t threads[6];
    UserRequest requests[6] = {
        {1, "Ali Hassan",    1, 3,  0},
        {2, "Sara Khan",     1, 3,  0},  // Same seat as Ali → race condition test!
        {3, "Bilal Ahmed",   1, 5,  0},
        {4, "Fatima Noor",   2, 1,  0},
        {5, "Usman Raza",    2, 1,  0},  // Same seat as Fatima → race condition test!
        {6, "Zara Malik",    3, 7,  0},
    };

    printf("\n  Starting 6 threads simultaneously...\n");
    for (int i = 0; i < 6; i++)
        pthread_create(&threads[i], NULL, book_seat, &requests[i]);

    for (int i = 0; i < 6; i++)
        pthread_join(threads[i], NULL);

    printf(GREEN "\n  All threads completed.\n" RESET);
}

// ─── INTERACTIVE MENU ────────────────────────────────────────
void print_header() {
    printf(BLUE "\n");
    printf("  ╔════════════════════════════════════════════════════╗\n");
    printf("  ║      🚂  RAILWAY RESERVATION SYSTEM  🚂            ║\n");
    printf("  ║         OS Project | Threads & Mutex               ║\n");
    printf("  ╚════════════════════════════════════════════════════╝\n");
    printf(RESET);
}

void print_menu() {
    printf(CYAN "\n  ┌─── MAIN MENU ────────────────────────────────┐\n" RESET);
    printf("  │  1. View All Trains                          │\n");
    printf("  │  2. View Seat Map                            │\n");
    printf("  │  3. Book a Seat                              │\n");
    printf("  │  4. Cancel a Booking                         │\n");
    printf("  │  5. View All Bookings                        │\n");
    printf("  │  6. Run Concurrent Booking Demo              │\n");
    printf("  │  0. Exit                                     │\n");
    printf(CYAN "  └──────────────────────────────────────────────┘\n" RESET);
    printf("  Enter choice: ");
}

int main() {
    srand(time(NULL));

    // Initialize semaphore (max 3 concurrent booking threads)
    sem_init(&booking_sem, 0, 3);

    init_trains();
    print_header();

    int choice;
    while (1) {
        print_menu();
        if (scanf("%d", &choice) != 1) { while(getchar()!='\n'); continue; }
        getchar(); // consume newline

        switch (choice) {

        case 1:
            printf(BLUE "\n  ═══ Available Trains ═══\n" RESET);
            for (int i = 0; i < MAX_TRAINS; i++)
                display_train_info(i);
            break;

        case 2: {
            printf("  Enter Train ID (1-%d): ", MAX_TRAINS);
            int tid; scanf("%d", &tid); getchar();
            if (tid < 1 || tid > MAX_TRAINS) { printf(RED "  Invalid train!\n" RESET); break; }
            display_seat_map(tid);
            break;
        }

        case 3: {
            printf(BLUE "\n  ─── Book a Seat ───\n" RESET);
            for (int i = 0; i < MAX_TRAINS; i++) display_train_info(i);

            UserRequest *req = malloc(sizeof(UserRequest));
            req->action = 0;

            printf("  Enter your name: ");
            fgets(req->name, MAX_NAME_LEN, stdin);
            req->name[strcspn(req->name, "\n")] = 0;

            printf("  Enter Train ID (1-%d): ", MAX_TRAINS);
            scanf("%d", &req->train_id); getchar();
            if (req->train_id < 1 || req->train_id > MAX_TRAINS) {
                printf(RED "  Invalid train!\n" RESET); free(req); break;
            }

            display_seat_map(req->train_id);
            printf("  Enter Seat Number (1-%d): ", MAX_SEATS);
            scanf("%d", &req->seat_number); getchar();
            if (req->seat_number < 1 || req->seat_number > MAX_SEATS) {
                printf(RED "  Invalid seat!\n" RESET); free(req); break;
            }

            req->user_id = total_bookings + 1;

            pthread_t t;
            pthread_create(&t, NULL, book_seat, req);
            pthread_join(t, NULL);
            free(req);
            break;
        }

        case 4: {
            printf(BLUE "\n  ─── Cancel a Booking ───\n" RESET);
            UserRequest *req = malloc(sizeof(UserRequest));
            req->action = 1;

            printf("  Enter your name (as booked): ");
            fgets(req->name, MAX_NAME_LEN, stdin);
            req->name[strcspn(req->name, "\n")] = 0;

            printf("  Enter Train ID (1-%d): ", MAX_TRAINS);
            scanf("%d", &req->train_id); getchar();

            printf("  Enter Seat Number (1-%d): ", MAX_SEATS);
            scanf("%d", &req->seat_number); getchar();

            req->user_id = 99;

            pthread_t t;
            pthread_create(&t, NULL, cancel_booking, req);
            pthread_join(t, NULL);
            free(req);
            break;
        }

        case 5:
            show_all_bookings();
            break;

        case 6:
            run_concurrent_demo();
            show_all_bookings();
            break;

        case 0:
            printf(GREEN "\n  Thank you for using Railway Reservation System!\n\n" RESET);
            // Cleanup
            for (int i = 0; i < MAX_TRAINS; i++)
                pthread_mutex_destroy(&trains[i].train_mutex);
            pthread_mutex_destroy(&log_mutex);
            pthread_mutex_destroy(&display_mutex);
            sem_destroy(&booking_sem);
            return 0;

        default:
            printf(RED "  Invalid choice!\n" RESET);
        }
    }
}
