char mqtt_server[80] = "example.tld";

char username[24] = "";
char password[24] = "";

uint16_t mqtt_port = 1883;

uint16_t mqtt_publish_interval = 60;
bool mqtt_publish_changes = true;

uint16_t uart_poll_interval = 5;
uint8_t uart_missed_limit = 6;
