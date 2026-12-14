// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <munit.h>

#include <chiaki/ffmpegdecoder.h>

#include <libavutil/frame.h>
#include <libavutil/avutil.h>

/* Helper: allocate an AVFrame with both timestamp fields set to AV_NOPTS_VALUE */
static AVFrame *alloc_blank_frame(void)
{
	AVFrame *f = av_frame_alloc();
	munit_assert_not_null(f);
	f->best_effort_timestamp = AV_NOPTS_VALUE;
	f->pts                   = AV_NOPTS_VALUE;
	return f;
}

/* pts = best_effort_timestamp * av_q2d(pkt_timebase) */
static MunitResult test_pts_from_best_effort(const MunitParameter params[], void *user)
{
	AVFrame *frame = alloc_blank_frame();
	frame->best_effort_timestamp = 12345;

	double pts = 0.0, dur = 0.0;
	/* 1/90000 timebase, 60 fps */
	chiaki_ffmpeg_frame_get_timing(
		frame,
		(AVRational){1, 90000},  /* pkt_timebase */
		(AVRational){0, 0},      /* ctx_timebase (invalid → not used) */
		(AVRational){60, 1},     /* framerate */
		&pts, &dur);

	munit_assert_double_equal(pts, 12345.0 / 90000.0, 9);
	munit_assert_double_equal(dur, 1.0 / 60.0, 9);

	av_frame_free(&frame);
	return MUNIT_OK;
}

/* best_effort_timestamp == AV_NOPTS_VALUE → fall back to frame->pts */
static MunitResult test_pts_fallback_to_pts(const MunitParameter params[], void *user)
{
	AVFrame *frame = alloc_blank_frame();
	frame->pts = 9000;  /* best_effort stays NOPTS */

	double pts = 0.0, dur = 0.0;
	chiaki_ffmpeg_frame_get_timing(
		frame,
		(AVRational){1, 90000},
		(AVRational){0, 0},
		(AVRational){30, 1},
		&pts, &dur);

	munit_assert_double_equal(pts, 9000.0 / 90000.0, 9);
	munit_assert_double_equal(dur, 1.0 / 30.0, 9);

	av_frame_free(&frame);
	return MUNIT_OK;
}

/* both timestamp fields == AV_NOPTS_VALUE → pts == 0.0 */
static MunitResult test_pts_both_nopts(const MunitParameter params[], void *user)
{
	AVFrame *frame = alloc_blank_frame();
	/* both stay AV_NOPTS_VALUE */

	double pts = -1.0, dur = 0.0;
	chiaki_ffmpeg_frame_get_timing(
		frame,
		(AVRational){1, 90000},
		(AVRational){0, 0},
		(AVRational){60, 1},
		&pts, &dur);

	munit_assert_double_equal(pts, 0.0, 9);

	av_frame_free(&frame);
	return MUNIT_OK;
}

/* pkt_timebase invalid → fall through to ctx_timebase */
static MunitResult test_timebase_fallback_to_ctx(const MunitParameter params[], void *user)
{
	AVFrame *frame = alloc_blank_frame();
	frame->best_effort_timestamp = 1000;

	double pts = 0.0, dur = 0.0;
	/* pkt_timebase invalid, ctx_timebase = 1/1000 */
	chiaki_ffmpeg_frame_get_timing(
		frame,
		(AVRational){0, 0},    /* invalid pkt_timebase */
		(AVRational){1, 1000}, /* ctx_timebase */
		(AVRational){60, 1},
		&pts, &dur);

	munit_assert_double_equal(pts, 1000.0 / 1000.0, 9);

	av_frame_free(&frame);
	return MUNIT_OK;
}

/* both timebases invalid → fall back to 1/1000000 (microsecond timebase) */
static MunitResult test_timebase_fallback_to_default(const MunitParameter params[], void *user)
{
	AVFrame *frame = alloc_blank_frame();
	frame->best_effort_timestamp = 1000000; /* 1 second in µs */

	double pts = 0.0, dur = 0.0;
	chiaki_ffmpeg_frame_get_timing(
		frame,
		(AVRational){0, 0},  /* invalid */
		(AVRational){0, 0},  /* invalid */
		(AVRational){60, 1},
		&pts, &dur);

	munit_assert_double_equal(pts, 1.0, 9);

	av_frame_free(&frame);
	return MUNIT_OK;
}

/* framerate invalid (0/0) → fps falls back to 60, duration = 1/60 */
static MunitResult test_duration_framerate_fallback(const MunitParameter params[], void *user)
{
	AVFrame *frame = alloc_blank_frame();
	frame->best_effort_timestamp = 0;

	double pts = 0.0, dur = 0.0;
	chiaki_ffmpeg_frame_get_timing(
		frame,
		(AVRational){1, 90000},
		(AVRational){0, 0},
		(AVRational){0, 0},  /* invalid framerate */
		&pts, &dur);

	munit_assert_double_equal(dur, 1.0 / 60.0, 9);

	av_frame_free(&frame);
	return MUNIT_OK;
}

/* 120 fps → duration = 1/120 */
static MunitResult test_duration_120fps(const MunitParameter params[], void *user)
{
	AVFrame *frame = alloc_blank_frame();
	frame->best_effort_timestamp = 0;

	double pts = 0.0, dur = 0.0;
	chiaki_ffmpeg_frame_get_timing(
		frame,
		(AVRational){1, 90000},
		(AVRational){0, 0},
		(AVRational){120, 1},
		&pts, &dur);

	munit_assert_double_equal(dur, 1.0 / 120.0, 9);

	av_frame_free(&frame);
	return MUNIT_OK;
}

static MunitResult test_v4l2m2m_availability(const MunitParameter params[], void *user)
{
	(void)params;
	(void)user;

	bool h264 = chiaki_ffmpeg_decoder_v4l2m2m_available(CHIAKI_CODEC_H264);
	bool hevc = chiaki_ffmpeg_decoder_v4l2m2m_available(CHIAKI_CODEC_H265);
#if defined(__linux__) && !defined(__ANDROID__)
	munit_assert_int(h264, ==, avcodec_find_decoder_by_name("h264_v4l2m2m") != NULL);
	munit_assert_int(hevc, ==, avcodec_find_decoder_by_name("hevc_v4l2m2m") != NULL);
#else
	munit_assert_false(h264);
	munit_assert_false(hevc);
#endif
	munit_assert_false(chiaki_ffmpeg_decoder_v4l2m2m_available(CHIAKI_CODEC_H265_HDR));
	return MUNIT_OK;
}

static MunitResult test_v4l2m2m_rejects_hdr(const MunitParameter params[], void *user)
{
	(void)params;
	(void)user;

	ChiakiFfmpegDecoder decoder = {0};
	ChiakiLog log;
	chiaki_log_init(&log, 0, NULL, NULL);
	ChiakiErrorCode err = chiaki_ffmpeg_decoder_init(&decoder, &log,
		CHIAKI_CODEC_H265_HDR, 60, "v4l2m2m", NULL, NULL, NULL);
	munit_assert_int(err, !=, CHIAKI_ERR_SUCCESS);
	munit_assert_null(decoder.codec_context);
	munit_assert_null(decoder.hw_device_ctx);
	return MUNIT_OK;
}

static MunitResult test_v4l2m2m_pixel_format(const MunitParameter params[], void *user)
{
	(void)params;
	(void)user;

	if(!chiaki_ffmpeg_decoder_v4l2m2m_available(CHIAKI_CODEC_H264))
		return MUNIT_SKIP;

	ChiakiFfmpegDecoder decoder = {0};
	decoder.av_codec = avcodec_find_decoder_by_name("h264_v4l2m2m");
	decoder.codec_context = avcodec_alloc_context3(decoder.av_codec);
	munit_assert_not_null(decoder.codec_context);
	munit_assert_int(chiaki_mutex_init(&decoder.mutex, false), ==, CHIAKI_ERR_SUCCESS);

	decoder.codec_context->pix_fmt = AV_PIX_FMT_NONE;
	munit_assert_int(chiaki_ffmpeg_decoder_get_pixel_format(&decoder), ==, AV_PIX_FMT_NV12);
	decoder.codec_context->pix_fmt = AV_PIX_FMT_YUV420P;
	munit_assert_int(chiaki_ffmpeg_decoder_get_pixel_format(&decoder), ==, AV_PIX_FMT_YUV420P);

	chiaki_ffmpeg_decoder_fini(&decoder);
	return MUNIT_OK;
}

MunitTest tests_ffmpegdecoder[] = {
	{
		"/pts_from_best_effort",
		test_pts_from_best_effort,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/pts_fallback_to_pts",
		test_pts_fallback_to_pts,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/pts_both_nopts",
		test_pts_both_nopts,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/timebase_fallback_to_ctx",
		test_timebase_fallback_to_ctx,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/timebase_fallback_to_default",
		test_timebase_fallback_to_default,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/duration_framerate_fallback",
		test_duration_framerate_fallback,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/duration_120fps",
		test_duration_120fps,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/v4l2m2m_availability",
		test_v4l2m2m_availability,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/v4l2m2m_rejects_hdr",
		test_v4l2m2m_rejects_hdr,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{
		"/v4l2m2m_pixel_format",
		test_v4l2m2m_pixel_format,
		NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL
	},
	{ NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL }
};
