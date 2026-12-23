#ifndef SPARK_LOOPER_COMMANDS_H
#define SPARK_LOOPER_COMMANDS_H

#include "SparkLooperControl.h"

/**
 * @brief Sequences looper actions against SparkLooperControl state.
 *
 * The caller supplies a sender accepting Request and returning success.
 * Recording may be deferred until the count-in reaches the next bar.
 */
class SparkLooperCommands {
public:
    enum Action {
        STOP_ALL, STOP_PLAYING, PLAY, RECORD, DUB, RETRY, STOP_RECORD, UNDO,
        REDO, DELETE_ALL, STOP_RECORD_AND_PLAY, PLAY_STOP, REC_DUB, UNDO_REDO
    };
    /** A looper command or a request for updated status. */
    struct Request {
        bool status;
        LooperCommand command;
    };

    explicit SparkLooperCommands(SparkLooperControl &looper) : looper_(looper) {}

    /** Execute an action, possibly sending multiple requests. */
    template <typename Sender>
    bool execute(Action action, Sender send) {
        switch (action) {
        case STOP_ALL: {
            const bool stopped = execute(STOP_PLAYING, send);
            const bool stoppedRecording = execute(STOP_RECORD, send);
            return stopped && stoppedRecording;
        }
        case STOP_PLAYING: {
            const bool result = send({false, SPK_LOOPER_CMD_STOP});
            if (result) {
                looper_.stop();
                looper_.reset();
                send({true, SPK_LOOPER_CMD_STOP});
            }
            return result;
        }
        case PLAY:
            if (!looper_.isPlaying()) {
                looper_.start();
                return send({false, SPK_LOOPER_CMD_PLAY});
            }
            return true;
        case RECORD:
            if (looper_.looperSetting().click) {
                send({false, SPK_LOOPER_CMD_COUNTIN});
                looper_.setCurrentBar(0);
            }
            looper_.start();
            recordPending_ = true;
            return true;
        case DUB: {
            const bool dubbed = send({false, SPK_LOOPER_CMD_DUB});
            looper_.start();
            const bool result = dubbed && send({false, SPK_LOOPER_CMD_PLAY});
            looper_.isPlaying() = true;
            return result;
        }
        case RETRY:
            send({false, SPK_LOOPER_CMD_RETRY});
            looper_.reset();
            return execute(RECORD, send);
        case STOP_RECORD: {
            bool result;
            if (looper_.isRecAvailable()) {
                result = send({false, SPK_LOOPER_CMD_STOP_DUB});
            } else {
                send({false, SPK_LOOPER_CMD_STOP_REC});
                result = send({false, SPK_LOOPER_CMD_REC_COMPLETE});
                looper_.reset();
            }
            send({true, SPK_LOOPER_CMD_STOP});
            return result;
        }
        case UNDO:
            return !looper_.canUndo() || send({false, SPK_LOOPER_CMD_UNDO});
        case REDO:
            return !looper_.canRedo() || send({false, SPK_LOOPER_CMD_REDO});
        case DELETE_ALL:
            return send({false, SPK_LOOPER_CMD_DELETE});
        case STOP_RECORD_AND_PLAY:
            execute(STOP_RECORD, send);
            return execute(PLAY, send);
        case PLAY_STOP:
            switch (looper_.playStopAction()) {
            case SparkLooperControl::STOP_ALL: return execute(STOP_ALL, send);
            case SparkLooperControl::STOP_PLAYING: return execute(STOP_PLAYING, send);
            case SparkLooperControl::PLAY: return execute(PLAY, send);
            default: break;
            }
            break;
        case REC_DUB:
            switch (looper_.recDubAction()) {
            case SparkLooperControl::RECORD: return execute(RECORD, send);
            case SparkLooperControl::STOP_RECORD_AND_PLAY: return execute(STOP_RECORD_AND_PLAY, send);
            case SparkLooperControl::DUB: return execute(DUB, send);
            case SparkLooperControl::STOP_RECORD: return execute(STOP_RECORD, send);
            default: break;
            }
            break;
        case UNDO_REDO:
            switch (looper_.undoRedoAction()) {
            case SparkLooperControl::UNDO: return execute(UNDO, send);
            case SparkLooperControl::REDO: return execute(REDO, send);
            default: return false;
            }
        }
        Serial.println("Unknown looper action.");
        return false;
    }

    /** Send a pending recording command once the count-in is complete. */
    template <typename Sender>
    void tick(Sender send) {
        if (recordPending_ && looper_.currentBar() != 0) {
            send({false, SPK_LOOPER_CMD_REC});
            recordPending_ = false;
        }
    }

private:
    SparkLooperControl &looper_;
    bool recordPending_ = false;
};

#endif
