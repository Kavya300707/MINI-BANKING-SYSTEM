#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <emscripten/emscripten.h>

#define ACC_FILE "/data/accounts.dat"
#define LOG_FILE "/data/transactions.dat"

struct Account {
    int accNo;
    char name[50];
    float balance;
};

struct Transaction {
    int accNo;
    char type[20];
    float amount;
    char timestamp[30];
};

#ifdef __cplusplus
extern "C" {
#endif

void initFS() {
    EM_ASM(
        if (!FS.analyzePath('/data').exists) {
            FS.mkdir('/data');
        }
        try {
            FS.mount(IDBFS, {}, '/data');
        } catch (e) {}
        FS.syncfs(true, function(err) {
            if (err) console.error(err);
        });
    );
}

void syncFS() {
    EM_ASM(
        FS.syncfs(false, function(err) {
            if (err) console.error(err);
        });
    );
}

void getCurrentTimestamp(char *buffer) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(buffer, 30, "%d-%m-%Y %H:%M:%S", t);
}

int accountExists(int accNo, struct Account *foundAccount) {
    FILE *fp = fopen(ACC_FILE, "rb");
    struct Account acc;

    if (fp == NULL) {
        return 0;
    }

    while (fread(&acc, sizeof(struct Account), 1, fp) == 1) {
        if (acc.accNo == accNo) {
            if (foundAccount != NULL) {
                *foundAccount = acc;
            }
            fclose(fp);
            return 1;
        }
    }

    fclose(fp);
    return 0;
}

void logTransaction(int accNo, const char *type, float amount) {
    FILE *fp = fopen(LOG_FILE, "ab");
    struct Transaction tr;

    if (fp == NULL) {
        printf("Error opening transaction log file\n");
        return;
    }

    tr.accNo = accNo;
    strncpy(tr.type, type, sizeof(tr.type) - 1);
    tr.type[sizeof(tr.type) - 1] = '\0';
    tr.amount = amount;
    getCurrentTimestamp(tr.timestamp);

    fwrite(&tr, sizeof(struct Transaction), 1, fp);
    fclose(fp);
    syncFS();
}

EMSCRIPTEN_KEEPALIVE
void createAccount(int accNo, const char *name, float balance) {
    FILE *fp = fopen(ACC_FILE, "ab");
    struct Account acc;

    if (fp == NULL) {
        printf("Error opening account file\n");
        return;
    }

    if (accNo <= 0) {
        printf("Account number must be positive\n");
        fclose(fp);
        return;
    }

    if (accountExists(accNo, NULL)) {
        printf("Account already exists\n");
        fclose(fp);
        return;
    }

    if (name == NULL || strlen(name) == 0) {
        printf("Name cannot be empty\n");
        fclose(fp);
        return;
    }

    if (balance < 0) {
        printf("Balance cannot be negative\n");
        fclose(fp);
        return;
    }

    acc.accNo = accNo;
    strncpy(acc.name, name, sizeof(acc.name) - 1);
    acc.name[sizeof(acc.name) - 1] = '\0';
    acc.balance = balance;

    fwrite(&acc, sizeof(struct Account), 1, fp);
    fclose(fp);
    syncFS();

    logTransaction(acc.accNo, "CREATE", acc.balance);
    printf("Account created successfully\n");
}

EMSCRIPTEN_KEEPALIVE
void depositMoney(int accNo, float amount) {
    FILE *fp = fopen(ACC_FILE, "rb");
    FILE *temp = fopen("/data/temp.dat", "wb");
    struct Account acc;
    int found = 0;

    if (fp == NULL || temp == NULL) {
        printf("Error opening file\n");
        if (fp != NULL) fclose(fp);
        if (temp != NULL) fclose(temp);
        return;
    }

    if (amount <= 0) {
        printf("Deposit amount must be greater than zero\n");
        fclose(fp);
        fclose(temp);
        return;
    }

    while (fread(&acc, sizeof(struct Account), 1, fp) == 1) {
        if (acc.accNo == accNo) {
            acc.balance += amount;
            found = 1;
        }
        fwrite(&acc, sizeof(struct Account), 1, temp);
    }

    fclose(fp);
    fclose(temp);

    remove(ACC_FILE);
    rename("/data/temp.dat", ACC_FILE);
    syncFS();

    if (found) {
        logTransaction(accNo, "DEPOSIT", amount);
        printf("Amount deposited successfully\n");
    } else {
        printf("Account not found\n");
    }
}

EMSCRIPTEN_KEEPALIVE
void withdrawMoney(int accNo, float amount) {
    FILE *fp = fopen(ACC_FILE, "rb");
    FILE *temp = fopen("/data/temp.dat", "wb");
    struct Account acc;
    int found = 0;
    int success = 0;

    if (fp == NULL || temp == NULL) {
        printf("Error opening file\n");
        if (fp != NULL) fclose(fp);
        if (temp != NULL) fclose(temp);
        return;
    }

    if (amount <= 0) {
        printf("Withdraw amount must be greater than zero\n");
        fclose(fp);
        fclose(temp);
        return;
    }

    while (fread(&acc, sizeof(struct Account), 1, fp) == 1) {
        if (acc.accNo == accNo) {
            found = 1;
            if (acc.balance >= amount) {
                acc.balance -= amount;
                success = 1;
            }
        }
        fwrite(&acc, sizeof(struct Account), 1, temp);
    }

    fclose(fp);
    fclose(temp);

    remove(ACC_FILE);
    rename("/data/temp.dat", ACC_FILE);
    syncFS();

    if (!found) {
        printf("Account not found\n");
    } else if (!success) {
        printf("Insufficient balance. Negative balance not allowed\n");
    } else {
        logTransaction(accNo, "WITHDRAW", amount);
        printf("Amount withdrawn successfully\n");
    }
}

EMSCRIPTEN_KEEPALIVE
void searchAccount(int accNo) {
    struct Account acc;

    if (accountExists(accNo, &acc)) {
        printf("Account Found\n");
        printf("Account Number: %d\n", acc.accNo);
        printf("Name: %s\n", acc.name);
        printf("Balance: %.2f\n", acc.balance);
    } else {
        printf("Account not found\n");
    }
}

EMSCRIPTEN_KEEPALIVE
void viewAccountSummary() {
    FILE *fp = fopen(ACC_FILE, "rb");
    struct Account acc;
    int count = 0;
    float total = 0;

    if (fp == NULL) {
        printf("No accounts found\n");
        return;
    }

    printf("----- Account Summary -----\n");
    while (fread(&acc, sizeof(struct Account), 1, fp) == 1) {
        printf("AccNo: %d | Name: %s | Balance: %.2f\n", acc.accNo, acc.name, acc.balance);
        count++;
        total += acc.balance;
    }

    printf("Total Accounts: %d\n", count);
    printf("Total Balance in Bank: %.2f\n", total);

    fclose(fp);
}

EMSCRIPTEN_KEEPALIVE
void showLastFiveTransactions(int accNo) {
    FILE *fp = fopen(LOG_FILE, "rb");
    struct Transaction tr;
    struct Transaction lastFive[5];
    int count = 0;
    int i, start;

    if (fp == NULL) {
        printf("No transaction log found\n");
        return;
    }

    while (fread(&tr, sizeof(struct Transaction), 1, fp) == 1) {
        if (tr.accNo == accNo) {
            lastFive[count % 5] = tr;
            count++;
        }
    }

    fclose(fp);

    if (count == 0) {
        printf("No transactions found for this account\n");
        return;
    }

    printf("Last 5 Transactions for Account %d:\n", accNo);

    if (count < 5) {
        for (i = 0; i < count; i++) {
            printf("%s | %s | %.2f | Recorded\n",
                   lastFive[i].timestamp,
                   lastFive[i].type,
                   lastFive[i].amount);
        }
    } else {
        start = count % 5;
        for (i = 0; i < 5; i++) {
            int index = (start + i) % 5;
            printf("%s | %s | %.2f | Recorded\n",
                   lastFive[index].timestamp,
                   lastFive[index].type,
                   lastFive[index].amount);
        }
    }
}

EMSCRIPTEN_KEEPALIVE
void processInput(const char* input) {
    if (strcmp(input, "help") == 0) {
        printf("Available commands: help, ping, summary\n");
    } else if (strcmp(input, "ping") == 0) {
        printf("Backend connected successfully\n");
    } else if (strcmp(input, "summary") == 0) {
        viewAccountSummary();
    } else {
        printf("Received input: %s\n", input);
    }
}

int main() {
    initFS();
    printf("Mini Banking System initialized\n");
    return 0;
}

#ifdef __cplusplus
}
#endif