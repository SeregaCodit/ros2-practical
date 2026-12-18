#pragma once

#include <string>
#include <vector>
#include <cstddef>

#include <net.h>
#include <opencv2/core.hpp>

namespace object_detector{

struct Detection
{
    int class_id;
    float confidence;
    cv::Rect2f bbox; 
};


struct DetectorConfig
{
    std::string model_param_path;
    std::string model_bin_path;

    std::string input_blob{"in0"};
    std::string output_blob{"out0"};

    int input_size{320};
    int num_threads{1};

    int num_classes{80};
    int output_channels{4 + num_classes};
    std::size_t max_detections{10};

    bool enable_fp16_opt{true};
    bool vulcan_compute{true};
};


struct Timings
{
    double preprocessing_ms{0};
    double inference_ms{0};
    double postprocessing_ms{0};
};


struct InferenceResult
{
    std::vector<Detection> detections;
    Timings timings;
};


class NcnnDetector
{
public:
    explicit NcnnDetector(
        const DetectorConfig & config
    );

    NcnnDetector(const NcnnDetector &) = delete;
    NcnnDetector & operator = (const NcnnDetector &) = delete;

    InferenceResult infer(
        const cv::Mat & bgr_img,
        float conf_threshold,
        float nms_threshold
    ) const;

private:
    struct LetterboxInfo{
        float scale;
        int pad_x;
        int pad_y;
    };


    ncnn::Mat preprocess(
        const cv::Mat & img,
        LetterboxInfo & info
    ) const;


    std::vector<Detection> postprocess(
        const ncnn::Mat & net_output,
        const LetterboxInfo & info,
        const cv::Size & orig_size,
        float conf_thresold,
        float nms_threshold
    ) const;


    static float intersection_over_union(
        const cv::Rect2f & a,
        const cv::Rect2f & b
    );


    std::vector<Detection> nms(
        std::vector<Detection> candidates,
        float threshold
    ) const;
    

    const DetectorConfig config_;
    ncnn::Net net_;
};
} // namespace object_detector