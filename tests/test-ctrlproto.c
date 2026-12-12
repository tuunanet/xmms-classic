#include <errno.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../libxmms/ctrlproto.h"

static void open_pair(int sv[2])
{
	int rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);

	g_assert_cmpint(rc, ==, 0);
}

static void close_pair(int sv[2])
{
	close(sv[0]);
	close(sv[1]);
}

static gsize read_exact(int fd, void *buf, size_t length)
{
	gsize done = 0;
	ssize_t got;

	while (done < length)
	{
		got = read(fd, (char *)buf + done, length - done);
		if (got <= 0)
			break;
		done += got;
	}
	return done;
}

static void test_layout_is_frozen(void)
{
	g_assert_cmpuint(sizeof(ClientPktHeader), ==, 8);
	g_assert_cmpuint(sizeof(ServerPktHeader), ==, 8);
	g_assert_cmpuint(offsetof(ClientPktHeader, version), ==, 0);
	g_assert_cmpuint(offsetof(ClientPktHeader, command), ==, 2);
	g_assert_cmpuint(offsetof(ClientPktHeader, data_length), ==, 4);
	g_assert_cmpuint(offsetof(ServerPktHeader, version), ==, 0);
	g_assert_cmpuint(offsetof(ServerPktHeader, data_length), ==, 4);

	g_assert_cmpint(CMD_GET_VERSION, ==, 0);
	g_assert_cmpint(CMD_PLAYLIST_ADD, ==, 1);
	g_assert_cmpint(CMD_PLAY, ==, 2);
	g_assert_cmpint(CMD_STOP, ==, 4);
	g_assert_cmpint(CMD_PING, ==, 31);
	g_assert_cmpint(CMD_QUIT, ==, 49);
	g_assert_cmpint(CMD_PLAYLIST_INS_URL_STRING, ==, 50);
	g_assert_cmpint(CMD_GET_PLAYLIST_POS_FROM_PLAYQUEUE_POS, ==, 60);
}

static void test_request_bytes(void)
{
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
	const unsigned char expected[] = { 0x01, 0x00, 0x1f, 0x00,
					   0x00, 0x00, 0x00, 0x00 };
#endif
	unsigned char bytes[8];
	int sv[2];

	open_pair(sv);
	g_assert_true(xmms_ctrl_send_request(sv[0], CMD_PING, NULL, 0));
	g_assert_cmpuint(read_exact(sv[1], bytes, sizeof (bytes)), ==, sizeof (bytes));
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
	g_assert_cmpmem(bytes, sizeof (bytes), expected, sizeof (expected));
#endif
	close_pair(sv);
}

static void test_request_payload_round_trip(void)
{
	unsigned char payload[12];
	ClientPktHeader hdr;
	gpointer data = NULL;
	gsize i;
	int sv[2];

	for (i = 0; i < sizeof (payload); i++)
		payload[i] = i + 1;

	open_pair(sv);
	g_assert_true(xmms_ctrl_send_request(sv[0], CMD_PLAYLIST_ADD,
					     payload, sizeof (payload)));
	g_assert_true(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.version, ==, XMMS_PROTOCOL_VERSION);
	g_assert_cmpuint(hdr.command, ==, CMD_PLAYLIST_ADD);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (payload));
	g_assert_nonnull(data);
	g_assert_cmpmem(data, hdr.data_length, payload, sizeof (payload));
	g_free(data);
	close_pair(sv);
}

static void test_reply_padding_stays_zero(void)
{
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
	const unsigned char expected[] = { 0x01, 0x00, 0x00, 0x00,
					   0x04, 0x00, 0x00, 0x00,
					   0xaa, 0xbb, 0xcc, 0xdd };
#endif
	unsigned char bytes[12];
	unsigned char payload[] = { 0xaa, 0xbb, 0xcc, 0xdd };
	int sv[2];

	open_pair(sv);
	g_assert_true(xmms_ctrl_send_reply(sv[0], payload, sizeof (payload)));
	g_assert_cmpuint(read_exact(sv[1], bytes, sizeof (bytes)), ==, sizeof (bytes));
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
	g_assert_cmpmem(bytes, sizeof (bytes), expected, sizeof (expected));
#endif
	close_pair(sv);
}

static void test_ack_is_empty_reply(void)
{
	ServerPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	unsigned char byte;
	ssize_t got;
	int sv[2];

	open_pair(sv);
	g_assert_true(xmms_ctrl_send_ack(sv[0]));
	g_assert_true(xmms_ctrl_recv_reply(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.version, ==, XMMS_PROTOCOL_VERSION);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(data);

	errno = 0;
	got = recv(sv[1], &byte, 1, MSG_DONTWAIT);
	g_assert_cmpint(got, ==, -1);
	g_assert_cmpint(errno, ==, EAGAIN);
	close_pair(sv);
}

static void test_string_keeps_nul(void)
{
	const char string[] = "skin";
	ClientPktHeader hdr;
	gpointer data = NULL;
	int sv[2];

	open_pair(sv);
	g_assert_true(xmms_ctrl_send_request(sv[0], CMD_SET_SKIN,
					     string, strlen(string) + 1));
	g_assert_true(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.data_length, ==, strlen(string) + 1);
	g_assert_cmpmem(data, hdr.data_length, string, strlen(string) + 1);
	g_assert_cmpint(((char *) data)[hdr.data_length - 1], ==, '\0');
	g_free(data);
	close_pair(sv);
}

static void test_truncated_header_is_rejected(void)
{
	ClientPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	open_pair(sv);
	written = write(sv[0], "abc", 3);
	g_assert_cmpint(written, ==, 3);
	shutdown(sv[0], SHUT_WR);
	g_assert_false(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_null(data);
	close_pair(sv);
}

static void test_truncated_payload_is_rejected(void)
{
	ClientPktHeader hdr = { XMMS_PROTOCOL_VERSION, CMD_PING, 8 };
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	open_pair(sv);
	written = write(sv[0], &hdr, sizeof (hdr));
	g_assert_cmpint(written, ==, sizeof (hdr));
	written = write(sv[0], "abc", 3);
	g_assert_cmpint(written, ==, 3);
	shutdown(sv[0], SHUT_WR);
	g_assert_false(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_null(data);
	close_pair(sv);
}

static void test_large_payload(void)
{
	guchar *payload;
	ClientPktHeader hdr;
	gpointer data = NULL;
	gsize i;
	int sv[2];

	payload = g_malloc(64 * 1024);
	for (i = 0; i < 64 * 1024; i++)
		payload[i] = (guchar) (i * 7);

	open_pair(sv);
	g_assert_true(xmms_ctrl_send_request(sv[0], CMD_PLAYLIST_ADD,
					     payload, 64 * 1024));
	g_assert_true(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.data_length, ==, 64 * 1024);
	g_assert_cmpmem(data, hdr.data_length, payload, 64 * 1024);
	g_free(data);
	g_free(payload);
	close_pair(sv);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ctrlproto/layout-is-frozen", test_layout_is_frozen);
	g_test_add_func("/ctrlproto/request-bytes", test_request_bytes);
	g_test_add_func("/ctrlproto/request-payload-round-trip",
			test_request_payload_round_trip);
	g_test_add_func("/ctrlproto/reply-padding-stays-zero",
			test_reply_padding_stays_zero);
	g_test_add_func("/ctrlproto/ack-is-empty-reply", test_ack_is_empty_reply);
	g_test_add_func("/ctrlproto/string-keeps-nul", test_string_keeps_nul);
	g_test_add_func("/ctrlproto/truncated-header-is-rejected",
			test_truncated_header_is_rejected);
	g_test_add_func("/ctrlproto/truncated-payload-is-rejected",
			test_truncated_payload_is_rejected);
	g_test_add_func("/ctrlproto/large-payload", test_large_payload);
	return g_test_run();
}
